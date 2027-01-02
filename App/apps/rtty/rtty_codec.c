#include "rtty_codec.h"

enum {
    RTTY_RX_IDLE = 0u,
    RTTY_RX_START,
    RTTY_RX_DATA,
    RTTY_RX_STOP,
    RTTY_CODE_FIGS = 27u,
    RTTY_CODE_LTRS = 31u,
    RTTY_CODE_CR = 8u,
    RTTY_CODE_LF = 2u
};

static const char letters[32] = {
    0, 'E', '\n', 'A', ' ', 'S', 'I', 'U',
    '\r', 'D', 'R', 'J', 'N', 'F', 'C', 'K',
    'T', 'Z', 'L', 'W', 'H', 'Y', 'P', 'Q',
    'O', 'B', 'G', 0, 'M', 'X', 'V', 0
};

static const char figures[32] = {
    0, '3', '\n', '-', ' ', '\'', '8', '7',
    '\r', '$', '4', 0, ',', '!', ':', '(',
    '5', '+', ')', '2', '#', '6', '0', '1',
    '9', '?', '&', 0, '.', '/', ';', 0
};

static uint32_t audio_tone_energy(
    const uint16_t samples[RTTY_AUDIO_WINDOW_SAMPLES], int32_t mean,
    int32_t coefficient)
{
    int32_t q1 = 0;
    int32_t q2 = 0;
    for (uint8_t i = 0u; i < RTTY_AUDIO_WINDOW_SAMPLES; i++) {
        const int32_t sample = ((int32_t)samples[i] - mean) >> 2;
        const int32_t q0 = sample + ((coefficient * q1) >> 14) - q2;
        q2 = q1;
        q1 = q0;
    }

    const int32_t energy =
        q1 * q1 + q2 * q2 - (((coefficient * q1) >> 14) * q2);
    return energy > 0 ? (uint32_t)energy : 0u;
}

bool rtty_classify_audio(const uint16_t samples[RTTY_AUDIO_WINDOW_SAMPLES],
                         bool *mark)
{
    if (samples == NULL || mark == NULL)
        return false;

    uint32_t sum = 0u;
    uint16_t minimum = UINT16_MAX;
    uint16_t maximum = 0u;
    for (uint8_t i = 0u; i < RTTY_AUDIO_WINDOW_SAMPLES; i++) {
        const uint16_t sample = samples[i];
        sum += sample;
        if (sample < minimum)
            minimum = sample;
        if (sample > maximum)
            maximum = sample;
    }
    if ((uint16_t)(maximum - minimum) < 24u)
        return false;

    const int32_t mean = (int32_t)(sum / RTTY_AUDIO_WINDOW_SAMPLES);
    const uint32_t mark_energy = audio_tone_energy(samples, mean, 22006);
    const uint32_t space_energy = audio_tone_energy(samples, mean, 19174);
    if (mark_energy > space_energy &&
        mark_energy - space_energy > space_energy / 4u) {
        *mark = true;
        return true;
    }
    if (space_energy > mark_energy &&
        space_energy - mark_energy > mark_energy / 4u) {
        *mark = false;
        return true;
    }
    return false;
}

static bool append(uint8_t code, uint8_t *codes, uint8_t capacity,
                   uint8_t *count)
{
    if (*count >= capacity)
        return false;
    codes[(*count)++] = code;
    return true;
}

static bool find_code(char c, uint8_t *code, bool *is_figures)
{
    if (c >= 'a' && c <= 'z')
        c = (char)(c - ('a' - 'A'));

    for (uint8_t i = 1u; i < 32u; i++) {
        if (i != RTTY_CODE_FIGS && i != RTTY_CODE_LTRS && letters[i] == c) {
            *code = i;
            *is_figures = false;
            return true;
        }
        if (i != RTTY_CODE_FIGS && i != RTTY_CODE_LTRS && figures[i] == c) {
            *code = i;
            *is_figures = true;
            return true;
        }
    }
    return false;
}

bool rtty_encode_text(const char *text, uint8_t text_len,
                      uint8_t *codes, uint8_t capacity, uint8_t *code_count)
{
    uint8_t count = 0u;
    bool in_figures = false;

    if (code_count != NULL)
        *code_count = 0u;
    if (text == NULL || codes == NULL || code_count == NULL ||
        text_len == 0u || text_len > RTTY_TEXT_MAX)
        return false;

    if (!append(RTTY_CODE_LTRS, codes, capacity, &count) ||
        !append(RTTY_CODE_CR, codes, capacity, &count) ||
        !append(RTTY_CODE_LF, codes, capacity, &count))
        return false;

    for (uint8_t i = 0u; i < text_len; i++) {
        uint8_t code;
        bool is_figures;
        if (!find_code(text[i], &code, &is_figures))
            return false;
        if (is_figures != in_figures) {
            if (!append(is_figures ? RTTY_CODE_FIGS : RTTY_CODE_LTRS,
                        codes, capacity, &count))
                return false;
            in_figures = is_figures;
        }
        if (!append(code, codes, capacity, &count))
            return false;
    }

    if (!append(RTTY_CODE_CR, codes, capacity, &count) ||
        !append(RTTY_CODE_LF, codes, capacity, &count) ||
        !append(RTTY_CODE_LTRS, codes, capacity, &count))
        return false;

    *code_count = count;
    return true;
}

bool rtty_decode_code(uint8_t code, bool *in_figures, char *out)
{
    if (in_figures == NULL || out == NULL || code >= 32u)
        return false;
    if (code == RTTY_CODE_FIGS) {
        *in_figures = true;
        return false;
    }
    if (code == RTTY_CODE_LTRS) {
        *in_figures = false;
        return false;
    }

    const char c = *in_figures ? figures[code] : letters[code];
    if (c == 0)
        return false;
    *out = c;
    return true;
}

void rtty_decoder_init(rtty_decoder_t *decoder)
{
    decoder->due = 0u;
    decoder->state = RTTY_RX_IDLE;
    decoder->bit_index = 0u;
    decoder->code = 0u;
    decoder->previous_mark = false;
    decoder->have_previous = false;
}

void rtty_decoder_gap(rtty_decoder_t *decoder)
{
    decoder->state = RTTY_RX_IDLE;
    decoder->bit_index = 0u;
    decoder->code = 0u;
    decoder->have_previous = false;
}

bool rtty_decoder_sample(rtty_decoder_t *decoder, bool mark,
                         uint32_t now, uint32_t bit_cycles,
                         uint8_t *code)
{
    if (decoder == NULL || code == NULL || bit_cycles == 0u)
        return false;

    bool complete = false;
    if (decoder->state == RTTY_RX_IDLE) {
        if (decoder->have_previous && decoder->previous_mark && !mark) {
            decoder->state = RTTY_RX_START;
            decoder->due = now + bit_cycles / 2u;
        }
    } else if ((int32_t)(now - decoder->due) >= 0) {
        if ((uint32_t)(now - decoder->due) > bit_cycles / 2u) {
            rtty_decoder_gap(decoder);
        } else if (decoder->state == RTTY_RX_START) {
            if (mark) {
                rtty_decoder_gap(decoder);
            } else {
                decoder->state = RTTY_RX_DATA;
                decoder->bit_index = 0u;
                decoder->code = 0u;
                decoder->due += bit_cycles;
            }
        } else if (decoder->state == RTTY_RX_DATA) {
            if (mark)
                decoder->code |= (uint8_t)(1u << decoder->bit_index);
            decoder->bit_index++;
            decoder->due += bit_cycles;
            if (decoder->bit_index == 5u)
                decoder->state = RTTY_RX_STOP;
        } else {
            if (mark) {
                *code = decoder->code;
                complete = true;
            }
            decoder->state = RTTY_RX_IDLE;
        }
    }

    decoder->previous_mark = mark;
    decoder->have_previous = true;
    return complete;
}
