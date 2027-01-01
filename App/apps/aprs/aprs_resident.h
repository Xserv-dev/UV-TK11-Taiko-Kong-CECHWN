#ifndef APPS_APRS_RESIDENT_H
#define APPS_APRS_RESIDENT_H

#include <stdint.h>
#include "apps/app_api.h"

extern const uint8_t gAprsResidentAssets[];
extern const uint32_t gAprsResidentAssetsSize;
void APRS_ResidentMain(const app_api_t *api);
bool APRS_ResidentLeafLoad(uint8_t id);

#endif
