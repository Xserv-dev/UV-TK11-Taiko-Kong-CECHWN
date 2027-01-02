#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../rtty_codec.h"

static void test_round_trip(void)
{
    static const char text[] = "HELLO 73";
    uint8_t codes[RTTY_CODE_MAX];
    uint8_t count = 0u;
    bool in_figures = false;
    char decoded[sizeof text];
    uint8_t used = 0u;

    assert(rtty_encode_text(text, (uint8_t)(sizeof text - 1u), codes,
                           sizeof codes, &count));
    for (uint8_t i = 0u; i < count; i++) {
        char c;
        if (rtty_decode_code(codes[i], &in_figures, &c) &&
            c != '\r' && c != '\n')
            decoded[used++] = c;
    }
    decoded[used] = '\0';
    assert(strcmp(decoded, text) == 0);
}

static void test_gkb_round_trip(void)
{
    static const char text[] = "GKB";
    uint8_t codes[RTTY_CODE_MAX];
    uint8_t count = 0u;
    bool in_figures = false;
    char decoded[sizeof text];
    uint8_t used = 0u;

    assert(rtty_encode_text(text, (uint8_t)(sizeof text - 1u), codes,
                           sizeof codes, &count));
    for (uint8_t i = 0u; i < count; i++) {
        char c;
        if (rtty_decode_code(codes[i], &in_figures, &c) &&
            c != '\r' && c != '\n')
            decoded[used++] = c;
    }
    decoded[used] = '\0';
    assert(strcmp(decoded, text) == 0);
}

static void test_rejects_unrepresentable_and_short_output(void)
{
    uint8_t codes[RTTY_CODE_MAX];
    uint8_t count = 99u;
    assert(!rtty_encode_text("@", 1u, codes, sizeof codes, &count));
    assert(count == 0u);
    assert(!rtty_encode_text("A", 1u, codes, 1u, &count));
    assert(count == 0u);
}

static bool frame_bit(uint8_t code, uint32_t t, uint32_t bit_cycles)
{
    if (t < bit_cycles)
        return false;
    if (t < bit_cycles * 6u) {
        const uint8_t bit = (uint8_t)(t / bit_cycles - 1u);
        return ((code >> bit) & 1u) != 0u;
    }
    return true;
}

static void test_receive_frame(void)
{
    const uint32_t bit_cycles = 2111747u;
    const uint32_t sample_cycles = 240000u;
    const uint8_t expected = 0x16u;
    rtty_decoder_t decoder;
    uint8_t actual = 0xFFu;
    bool completed = false;

    rtty_decoder_init(&decoder);
    (void)rtty_decoder_sample(&decoder, true, 0u, bit_cycles, &actual);
    for (uint32_t t = sample_cycles; t < bit_cycles * 9u; t += sample_cycles) {
        const bool mark = frame_bit(expected, t, bit_cycles);
        if (rtty_decoder_sample(&decoder, mark, t, bit_cycles, &actual))
            completed = true;
    }
    assert(completed);
    assert(actual == expected);
}

static void test_rejects_false_start(void)
{
    const uint32_t bit_cycles = 2111747u;
    rtty_decoder_t decoder;
    uint8_t actual = 0xFFu;

    rtty_decoder_init(&decoder);
    (void)rtty_decoder_sample(&decoder, true, 0u, bit_cycles, &actual);
    (void)rtty_decoder_sample(&decoder, false, bit_cycles / 4u,
                              bit_cycles, &actual);
    (void)rtty_decoder_sample(&decoder, true, bit_cycles / 2u,
                              bit_cycles, &actual);
    assert(!rtty_decoder_sample(&decoder, true, bit_cycles, bit_cycles,
                                &actual));
    assert(actual == 0xFFu);
}

static void synthesize_tone(uint16_t samples[RTTY_AUDIO_WINDOW_SAMPLES],
                            int32_t cosine_step, int32_t sine_step)
{
    int32_t sine = 0;
    int32_t cosine = 32767;
    for (uint8_t i = 0u; i < RTTY_AUDIO_WINDOW_SAMPLES; i++) {
        samples[i] = (uint16_t)(2048 + ((sine * 700) >> 15));
        const int32_t next_sine =
            (sine * cosine_step + cosine * sine_step) >> 15;
        const int32_t next_cosine =
            (cosine * cosine_step - sine * sine_step) >> 15;
        sine = next_sine;
        cosine = next_cosine;
    }
}

static void test_audio_tone_classification(void)
{
    uint16_t samples[RTTY_AUDIO_WINDOW_SAMPLES];
    bool mark = false;

    synthesize_tone(samples, 22006, 24279);
    assert(rtty_classify_audio(samples, &mark));
    assert(mark);

    synthesize_tone(samples, 19174, 26573);
    assert(rtty_classify_audio(samples, &mark));
    assert(!mark);

    memset(samples, 0x00, sizeof samples);
    assert(!rtty_classify_audio(samples, &mark));
}

int main(void)
{
    test_round_trip();
    test_gkb_round_trip();
    test_rejects_unrepresentable_and_short_output();
    test_receive_frame();
    test_rejects_false_start();
    test_audio_tone_classification();
    return 0;
}
