#ifndef APP_CSS_CODES_H
#define APP_CSS_CODES_H

#include <stdint.h>

#define CSS_CTCSS_COUNT 50u
#define CSS_DCS_COUNT 104u

extern const uint16_t CSS_CTCSS_TENTHS_HZ[CSS_CTCSS_COUNT];

uint16_t CSS_DCS_Code(uint8_t index);
uint32_t CSS_DCS_Codeword(uint8_t index, uint8_t inverted);

#endif
