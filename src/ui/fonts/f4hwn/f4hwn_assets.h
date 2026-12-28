#ifndef F4HWN_ASSETS_H
#define F4HWN_ASSETS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define FW_ASSET

static inline void FW_ASSETS_Read(const uint8_t *source, uint8_t *destination,
                                  size_t length) {
  memcpy(destination, source, length);
}

#endif
