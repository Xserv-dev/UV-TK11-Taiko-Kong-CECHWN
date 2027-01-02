#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../app_api.h"
#include "rtty_codec.h"

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif

#define REG_SQL_STATUS  0x0Cu
#define REG_TONE1_WORD  0x71u
#define REG_TONE_ENABLE 0x70u
#ifdef RTTY_UVK5V3
#define AUDIO_SAMPLE_CYCLES (48000000u / 9600u)
#define MULTITAP_TIMEOUT_SAMPLES 7680u
#else
#define REG_AF_COUNTER  0x6Eu
#define AUDIO_SAMPLE_CYCLES 240000u
#define MULTITAP_TIMEOUT_SAMPLES 160u
#define BATTERY_SAMPLES 100u
#define AF_COUNTER_TONE_TOLERANCE_HZ 70u
#endif

#define MARK_HZ             1275u
#define SPACE_HZ            1445u
#define UI_REFRESH_CYCLES   4800000u
#define BAUDOT_BIT_CYCLES   ((uint32_t)((4800000000ull + 1136u) / 2273u))

enum {
    SCREEN_RX = 0u,
    SCREEN_EDIT,
    SCREEN_TX,
    RX_LINES = 4u,
    RX_LINE_CHARS = 18u
};

typedef struct {
    const app_api_t *api;
    rtty_decoder_t decoder;
    uint8_t screen;
    uint8_t held_key;
    uint8_t rx_line;
    uint8_t rx_lengths[RX_LINES];
    char rx_lines[RX_LINES][RX_LINE_CHARS + 1u];
    char draft[RTTY_TEXT_MAX + 1u];
    uint8_t draft_len;
    uint8_t cursor;
    uint8_t pending_key;
    uint8_t pending_cycle;
    uint16_t pending_age;
    uint8_t invalid_samples;
#ifndef RTTY_UVK5V3
    uint8_t candidate_samples;
    bool candidate_mark;
#endif
#ifdef RTTY_UVK5V3
    uint16_t audio_window[RTTY_AUDIO_WINDOW_SAMPLES];
    uint8_t audio_window_used;
#endif
    bool figures;
    bool rx_figures;
    bool running;
    bool dirty;
    const char *status;
} rtty_app_t;

static rtty_app_t g;

static uint8_t text_length(const char *text)
{
    uint8_t n = 0u;
    while (text[n] != '\0')
        n++;
    return n;
}

static void clear_rx_text(void)
{
    for (uint8_t i = 0u; i < RX_LINES; i++) {
        g.rx_lengths[i] = 0u;
        g.rx_lines[i][0] = '\0';
    }
    g.rx_line = 0u;
}

static void append_rx_char(char c)
{
    if (c == '\r')
        return;
    if (c == '\n' || g.rx_lengths[g.rx_line] == RX_LINE_CHARS) {
        g.rx_line = (uint8_t)((g.rx_line + 1u) % RX_LINES);
        g.rx_lengths[g.rx_line] = 0u;
        g.rx_lines[g.rx_line][0] = '\0';
        if (c == '\n')
            return;
    }
    uint8_t n = g.rx_lengths[g.rx_line];
    g.rx_lines[g.rx_line][n++] = c;
    g.rx_lines[g.rx_line][n] = '\0';
    g.rx_lengths[g.rx_line] = n;
    g.dirty = true;
}

static void draw_header(const char *title)
{
    const uint8_t width = (uint8_t)(2u + text_length(title) * 4u);
    g.api->display_clear();
    g.api->status_clear();
    g.api->print_inverse(title, 2u, 0u, true, true, width);
    g.api->print_tiny(APP_VERSION, (uint8_t)(width + 3u), 1u, true, false);
    g.api->draw_battery();
}

static void draw_rx(void)
{
    draw_header("RTTY RX");
    for (uint8_t row = 0u; row < RX_LINES; row++) {
        const uint8_t index = (uint8_t)((g.rx_line + 1u + row) % RX_LINES);
        g.api->print_normal(g.rx_lines[index], 0u, 127u, (uint8_t)(row + 1u));
    }
    g.api->print_tiny(g.status, 1u, 42u, false, false);
    g.api->print_tiny("1 EDIT  M SEND  0 CLEAR", 1u, 50u, false, false);
}

static void draw_edit(void)
{
    char first[RX_LINE_CHARS + 1u];
    char second[RX_LINE_CHARS + 1u];
    uint8_t first_len = g.draft_len < RX_LINE_CHARS
                      ? g.draft_len : RX_LINE_CHARS;
    uint8_t second_len = (uint8_t)(g.draft_len - first_len);

    for (uint8_t i = 0u; i < first_len; i++)
        first[i] = g.draft[i];
    first[first_len] = '\0';
    for (uint8_t i = 0u; i < second_len; i++)
        second[i] = g.draft[first_len + i];
    second[second_len] = '\0';

    draw_header("RTTY EDIT");
    g.api->print_normal(g.figures ? "FIGURES" : "LETTERS", 0u, 127u, 1u);
    g.api->print_normal(first, 0u, 127u, 2u);
    g.api->print_normal(second, 0u, 127u, 3u);
    g.api->print_tiny("^", (uint8_t)((g.cursor < RX_LINE_CHARS
                        ? g.cursor : g.cursor - RX_LINE_CHARS) * 6u),
                      g.cursor < RX_LINE_CHARS ? 23u : 31u, false, false);
    g.api->print_tiny(g.status, 1u, 35u, false, false);
    g.api->print_tiny("2-9 ABC  * DIGITS  F DEL", 1u, 42u, false, false);
    g.api->print_tiny("UP/DN CURSOR  M SEND", 1u, 50u, false, false);
}

static void draw_tx(void)
{
    draw_header("RTTY TX");
    g.api->print_normal(g.draft, 0u, 127u, 2u);
    g.api->print_tiny(g.status, 1u, 50u, false, false);
}

static void draw(void)
{
    if (g.screen == SCREEN_EDIT)
        draw_edit();
    else if (g.screen == SCREEN_TX)
        draw_tx();
    else
        draw_rx();
    g.api->blit_status();
    g.api->blit_full();
    g.dirty = false;
}

#ifndef RTTY_UVK5V3
static bool classify_af_frequency(uint16_t raw, bool *mark)
{
    const uint32_t n = raw >> 9;
    const uint32_t r = raw & 0x01FFu;
    if (n == 0u || r == 0u)
        return false;

    const uint32_t denominator = r * 8u;
    const uint32_t frequency =
        (n * 203125u + denominator / 2u) / denominator;
    const uint32_t mark_error = frequency > MARK_HZ
                              ? frequency - MARK_HZ : MARK_HZ - frequency;
    const uint32_t space_error = frequency > SPACE_HZ
                               ? frequency - SPACE_HZ : SPACE_HZ - frequency;
    if (mark_error <= AF_COUNTER_TONE_TOLERANCE_HZ &&
        mark_error < space_error) {
        *mark = true;
        return true;
    }
    if (space_error <= AF_COUNTER_TONE_TOLERANCE_HZ &&
        space_error < mark_error) {
        *mark = false;
        return true;
    }
    return false;
}
#endif

static void decode_mark_sample(uint32_t now, bool valid, bool mark)
{
    if (!valid) {
#ifndef RTTY_UVK5V3
        g.candidate_samples = 0u;
#endif
        if (++g.invalid_samples >= 4u) {
            rtty_decoder_gap(&g.decoder);
            g.rx_figures = false;
        }
        return;
    }

    g.invalid_samples = 0u;
#ifndef RTTY_UVK5V3
    if (g.candidate_samples == 0u || g.candidate_mark != mark) {
        g.candidate_mark = mark;
        g.candidate_samples = 1u;
        return;
    }
    if (g.candidate_samples < 2u)
        g.candidate_samples++;
#endif

    uint8_t code;
    if (rtty_decoder_sample(&g.decoder, mark, now, BAUDOT_BIT_CYCLES, &code)) {
        char c;
        if (rtty_decode_code(code, &g.rx_figures, &c))
            append_rx_char(c);
    }
}

#ifndef RTTY_UVK5V3
static void receive_sample(uint32_t now)
{
    bool mark = false;
    const bool valid = (g.api->bk_read(REG_SQL_STATUS) & 2u) != 0u &&
        classify_af_frequency(g.api->bk_read(REG_AF_COUNTER), &mark);
    decode_mark_sample(now, valid, mark);
}
#else
static void receive_audio_window(
    const uint16_t samples[RTTY_AUDIO_WINDOW_SAMPLES], uint32_t now)
{
    bool mark = false;
    const bool valid = (g.api->bk_read(REG_SQL_STATUS) & 2u) != 0u &&
        rtty_classify_audio(samples, &mark);
    decode_mark_sample(now, valid, mark);
}
#endif

static uint16_t tone_word(uint16_t hz)
{
    return (uint16_t)(((uint32_t)hz * 1032444u + 50000u) / 100000u);
}

static void wait_until(uint32_t deadline)
{
    while ((int32_t)(g.api->cycles_48mhz() - deadline) < 0) {}
}

static void transmit_bit(uint32_t *next, uint16_t *current_word, bool mark)
{
    const uint16_t word = tone_word(mark ? MARK_HZ : SPACE_HZ);
    wait_until(*next);
    *next += BAUDOT_BIT_CYCLES;
    if (word != *current_word) {
        g.api->bk_write(REG_TONE1_WORD, word);
        *current_word = word;
    }
}

static void transmit_code(uint8_t code, uint32_t *next,
                          uint16_t *current_word)
{
    transmit_bit(next, current_word, false);
    for (uint8_t bit = 0u; bit < 5u; bit++)
        transmit_bit(next, current_word, ((code >> bit) & 1u) != 0u);

    transmit_bit(next, current_word, true);
    const uint32_t stop_end = *next + BAUDOT_BIT_CYCLES / 2u;
    wait_until(stop_end);
    *next = stop_end;
}

static bool transmit_message(void)
{
    uint8_t codes[RTTY_CODE_MAX];
    uint8_t count = 0u;

    if (!rtty_encode_text(g.draft, g.draft_len, codes, sizeof codes, &count)) {
        g.status = "UNSUPPORTED TEXT";
        g.dirty = true;
        return false;
    }
    if (g.api->tx_state() != 0u) {
        g.status = "TX BLOCKED";
        g.dirty = true;
        return false;
    }

    g.screen = SCREEN_TX;
#ifdef RTTY_UVK5V3
    g.audio_window_used = 0u;
#endif
    g.status = "KEYING";
    g.dirty = true;
    draw();

    g.api->tx_set_params();
    g.api->tx_tone(MARK_HZ);
    uint16_t current_word = tone_word(MARK_HZ);
    uint32_t next = g.api->cycles_48mhz() + BAUDOT_BIT_CYCLES * 4u;
    bool aborted = false;

    for (uint8_t i = 0u; i < count; i++) {
        if (g.api->get_key() == APP_KEY_EXIT) {
            aborted = true;
            break;
        }
        transmit_code(codes[i], &next, &current_word);
    }

    wait_until(next + BAUDOT_BIT_CYCLES * 3u);
    g.api->tx_mute(true);
    g.api->bk_write(REG_TONE_ENABLE, 0u);
    g.api->tx_end();
#ifdef RTTY_UVK5V3
    g.api->af_capture_open();
    g.api->audio_path(true);
#endif

    g.status = aborted ? "ABORTED" : "SENT";
    g.screen = SCREEN_RX;
#ifndef RTTY_UVK5V3
    g.candidate_samples = 0u;
#endif
#ifdef RTTY_UVK5V3
    g.audio_window_used = 0u;
#endif
    rtty_decoder_gap(&g.decoder);
    g.rx_figures = false;
    g.held_key = APP_KEY_INVALID;
    g.dirty = true;
    return !aborted;
}

static bool insert_char(char c)
{
    if (g.draft_len >= RTTY_TEXT_MAX) {
        g.status = "DRAFT FULL";
        g.dirty = true;
        return false;
    }
    for (uint8_t i = g.draft_len; i > g.cursor; i--)
        g.draft[i] = g.draft[i - 1u];
    g.draft[g.cursor++] = c;
    g.draft_len++;
    g.draft[g.draft_len] = '\0';
    g.dirty = true;
    return true;
}

static void replace_char(uint8_t pos, char c)
{
    if (pos < g.draft_len) {
        g.draft[pos] = c;
        g.dirty = true;
    }
}

static void add_key_char(uint8_t key)
{
    static const char *const groups[10] = {
        " ", ".,?!-", "ABC", "DEF", "GHI",
        "JKL", "MNO", "PQRS", "TUV", "WXYZ"
    };
    const char *group;
    uint8_t length = 0u;
    if (g.figures) {
        (void)insert_char((char)('0' + key));
        g.pending_key = APP_KEY_INVALID;
        return;
    }

    group = groups[key];
    while (group[length] != '\0')
        length++;
    if (g.pending_key == key && g.pending_age < MULTITAP_TIMEOUT_SAMPLES &&
        g.cursor != 0u) {
        g.pending_cycle = (uint8_t)((g.pending_cycle + 1u) % length);
        replace_char((uint8_t)(g.cursor - 1u), group[g.pending_cycle]);
    } else {
        g.pending_cycle = 0u;
        if (!insert_char(group[0]))
            return;
    }
    g.pending_key = key;
    g.pending_age = 0u;
}

static void erase_before_cursor(void)
{
    if (g.cursor == 0u)
        return;
    for (uint8_t i = (uint8_t)(g.cursor - 1u); i + 1u < g.draft_len; i++)
        g.draft[i] = g.draft[i + 1u];
    g.cursor--;
    g.draft[--g.draft_len] = '\0';
    g.pending_key = APP_KEY_INVALID;
    g.dirty = true;
}

static void move_cursor(uint8_t key)
{
    const int8_t direction = g.api->nav_dir(key);
    if (direction > 0 && g.cursor < g.draft_len)
        g.cursor++;
    else if (direction < 0 && g.cursor > 0u)
        g.cursor--;
    g.pending_key = APP_KEY_INVALID;
    g.dirty = true;
}

static void handle_key(uint8_t key)
{
    if (key == APP_KEY_SAVER || key == APP_KEY_WAKE) {
        g.held_key = APP_KEY_INVALID;
        g.dirty = true;
        return;
    }
    if (key == APP_KEY_INVALID) {
        g.held_key = APP_KEY_INVALID;
        return;
    }
    if (key == g.held_key)
        return;
    g.held_key = key;
    g.api->backlight_on();

    if (g.screen == SCREEN_EDIT) {
        if (key <= APP_KEY_9) {
            add_key_char(key);
        } else if (key == APP_KEY_STAR) {
            g.figures = !g.figures;
            g.pending_key = APP_KEY_INVALID;
            g.dirty = true;
        } else if (key == APP_KEY_F) {
            erase_before_cursor();
        } else if (key == APP_KEY_UP || key == APP_KEY_DOWN) {
            move_cursor(key);
        } else if (key == APP_KEY_MENU) {
            if (g.draft_len != 0u) {
                (void)transmit_message();
            } else {
                g.status = "EMPTY DRAFT";
                g.dirty = true;
            }
        } else if (key == APP_KEY_EXIT) {
            g.screen = SCREEN_RX;
            g.pending_key = APP_KEY_INVALID;
            g.dirty = true;
        }
        return;
    }

    if (key == APP_KEY_1) {
        g.screen = SCREEN_EDIT;
        g.pending_key = APP_KEY_INVALID;
        g.dirty = true;
    } else if (key == APP_KEY_MENU) {
        if (g.draft_len != 0u)
            (void)transmit_message();
        else {
            g.status = "EMPTY DRAFT";
            g.dirty = true;
        }
    } else if (key == APP_KEY_0) {
        clear_rx_text();
        rtty_decoder_gap(&g.decoder);
        g.rx_figures = false;
        g.dirty = true;
    } else if (key == APP_KEY_EXIT) {
        g.running = false;
    }
}

__attribute__((section(".text.entry"), used))
void app_main(const app_api_t *api)
{
    if (api == NULL || api->api_level < 3u ||
        api->api_size < offsetof(app_api_t, cycles_48mhz) +
                        sizeof api->cycles_48mhz ||
        api->get_key == NULL || api->bk_read == NULL ||
        api->bk_write == NULL || api->cycles_48mhz == NULL ||
        api->tx_state == NULL || api->tx_set_params == NULL ||
        api->tx_tone == NULL || api->tx_mute == NULL ||
        api->tx_end == NULL || api->set_af == NULL ||
        api->set_agc == NULL || api->audio_path == NULL ||
        api->print_normal == NULL || api->print_inverse == NULL ||
        api->print_tiny == NULL || api->display_clear == NULL ||
        api->status_clear == NULL || api->draw_battery == NULL ||
        api->blit_status == NULL || api->blit_full == NULL ||
        api->backlight_on == NULL || api->backlight_update == NULL ||
        api->battery_sample == NULL || api->nav_dir == NULL
#ifdef RTTY_UVK5V3
        || api->af_capture_open == NULL ||
        api->af_capture_sample == NULL || api->af_capture_close == NULL
#endif
       )
        return;

    g.api = api;
    g.screen = SCREEN_RX;
    g.held_key = APP_KEY_INVALID;
    g.pending_key = APP_KEY_INVALID;
    g.running = true;
    g.dirty = true;
    g.status = "READY";
    rtty_decoder_init(&g.decoder);
#ifndef RTTY_UVK5V3
    g.candidate_samples = 0u;
#endif
    clear_rx_text();

    api->backlight_on();
#ifdef RTTY_UVK5V3
    api->af_capture_open();
#endif
    api->set_agc(true);
    api->set_af(APP_AF_FM);
    api->audio_path(true);

    uint32_t next_ui = api->cycles_48mhz();
    uint32_t next_sample = next_ui;
#ifdef RTTY_UVK5V3
    uint32_t next_battery = next_ui + 24000000u;
#else
    uint16_t battery_count = 0u;
#endif
    while (g.running) {
        const uint32_t now = api->cycles_48mhz();
        if ((int32_t)(now - next_sample) >= 0) {
            next_sample = now + AUDIO_SAMPLE_CYCLES;
            if (g.screen == SCREEN_RX || g.screen == SCREEN_EDIT) {
#ifdef RTTY_UVK5V3
                g.audio_window[g.audio_window_used++] =
                    api->af_capture_sample();
                if (g.audio_window_used == RTTY_AUDIO_WINDOW_SAMPLES) {
                    const uint32_t center = now -
                        AUDIO_SAMPLE_CYCLES * (RTTY_AUDIO_WINDOW_SAMPLES / 2u);
                    receive_audio_window(g.audio_window, center);
                    g.audio_window_used = 0u;
                }
#else
                receive_sample(now);
#endif
            }
            if (g.pending_key != APP_KEY_INVALID &&
                ++g.pending_age >= MULTITAP_TIMEOUT_SAMPLES)
                g.pending_key = APP_KEY_INVALID;
#ifdef RTTY_UVK5V3
            if ((int32_t)(now - next_battery) >= 0) {
                api->battery_sample();
                g.audio_window_used = 0u;
                next_battery = now + 24000000u;
            }
#else
            if (++battery_count >= BATTERY_SAMPLES) {
                battery_count = 0u;
                api->battery_sample();
            }
#endif
        }

        handle_key(api->get_key());
        api->backlight_update();

        if (g.dirty || (int32_t)(now - next_ui) >= 0) {
            draw();
            next_ui = now + UI_REFRESH_CYCLES;
        }
    }

    api->audio_path(false);
#ifdef RTTY_UVK5V3
    api->af_capture_close();
#endif
    api->set_af(APP_AF_MUTE);
}
