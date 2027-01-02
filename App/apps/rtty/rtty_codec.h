#ifndef RTTY_CODEC_H
#define RTTY_CODEC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RTTY_TEXT_MAX 24u
#define RTTY_CODE_MAX (RTTY_TEXT_MAX * 2u + 6u)
#define RTTY_AUDIO_WINDOW_SAMPLES 32u

typedef struct {
    uint32_t due;
    uint8_t state;
    uint8_t bit_index;
    uint8_t code;
    bool previous_mark;
    bool have_previous;
} rtty_decoder_t;

bool rtty_encode_text(const char *text, uint8_t text_len,
                      uint8_t *codes, uint8_t capacity, uint8_t *code_count);
bool rtty_decode_code(uint8_t code, bool *figures, char *out);
bool rtty_classify_audio(const uint16_t samples[RTTY_AUDIO_WINDOW_SAMPLES],
                         bool *mark);

void rtty_decoder_init(rtty_decoder_t *decoder);
void rtty_decoder_gap(rtty_decoder_t *decoder);
bool rtty_decoder_sample(rtty_decoder_t *decoder, bool mark,
                         uint32_t now, uint32_t bit_cycles,
                         uint8_t *code);

#endif
