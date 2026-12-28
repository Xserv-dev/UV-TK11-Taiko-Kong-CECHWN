/* Copyright 2023 Dual Tachyon
 * https://github.com/DualTachyon
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "css_codes.h"

const uint16_t CSS_CTCSS_TENTHS_HZ[CSS_CTCSS_COUNT] = {
     670,  693,  719,  744,  770,  797,  825,  854,  885,  915,
     948,  974, 1000, 1035, 1072, 1109, 1148, 1188, 1230, 1273,
    1318, 1365, 1413, 1462, 1514, 1567, 1598, 1622, 1655, 1679,
    1713, 1738, 1773, 1799, 1835, 1862, 1899, 1928, 1966, 1995,
    2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541,
};

static const uint8_t DCS_OPTIONS_LOW[CSS_DCS_COUNT] = {
    0x13, 0x15, 0x16, 0x19, 0x1A, 0x1E, 0x23, 0x27,
    0x29, 0x2B, 0x2C, 0x35, 0x39, 0x3A, 0x3B, 0x3C,
    0x4C, 0x4D, 0x4E, 0x52, 0x55, 0x59, 0x5A, 0x5C,
    0x63, 0x65, 0x6A, 0x6D, 0x6E, 0x72, 0x75, 0x7A,
    0x7C, 0x85, 0x8A, 0x93, 0x95, 0x96, 0xA3, 0xA4,
    0xA5, 0xA6, 0xA9, 0xAA, 0xAD, 0xB1, 0xB3, 0xB5,
    0xB6, 0xB9, 0xBC, 0xC6, 0xC9, 0xCD, 0xD5, 0xD9,
    0xDA, 0xE3, 0xE6, 0xE9, 0xEE, 0xF4, 0xF5, 0xF9,
    0x09, 0x0A, 0x0B, 0x13, 0x19, 0x1A, 0x25, 0x26,
    0x2A, 0x2C, 0x2D, 0x32, 0x34, 0x35, 0x36, 0x43,
    0x46, 0x4E, 0x53, 0x56, 0x5A, 0x66, 0x75, 0x86,
    0x8A, 0x94, 0x97, 0x99, 0x9A, 0xAC, 0xB2, 0xB4,
    0xC3, 0xCA, 0xD3, 0xD9, 0xDA, 0xDC, 0xE3, 0xEC,
};

uint16_t CSS_DCS_Code(uint8_t index) {
  if (index >= CSS_DCS_COUNT)
    return 0;
  return (uint16_t)(DCS_OPTIONS_LOW[index] | (index >= 64u ? 0x100u : 0u));
}

uint32_t CSS_DCS_Codeword(uint8_t index, uint8_t inverted) {
  if (index >= CSS_DCS_COUNT)
    return 0;

  uint32_t word = CSS_DCS_Code(index) + 0x800u;
  uint32_t remainder = word;
  for (uint8_t bit = 0; bit < 12u; bit++) {
    remainder <<= 1;
    if (remainder & 0x1000u)
      remainder ^= 0x08EAu;
  }
  word |= (remainder & 0x0FFEu) << 11;
  return inverted != 0u ? word ^ 0x7FFFFFu : word;
}
