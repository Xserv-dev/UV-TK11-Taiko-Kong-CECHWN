#ifndef APP_BACKLIGHT_H
#define APP_BACKLIGHT_H

#include "type.h"

/* Backlighting LCD (A12) shimmer-dimming BL max/min into k1-fw.
 * Brightness level 0..BL_MAX_LEVEL: 0 — switched off, BL_MAX_LEVEL — complete.
 * Carrier ~22.7 kHz (timer TIMER1, step 11 us, 4 phase) — higher-sound
 * range, so you don't hear SHEAM. */
#define BL_MAX_LEVEL 4

void BL_Init(void);

/* Brightly. + timer restart (keystroke / noise-making). */
void BL_Activity(void);
/* Put it down. BL min (half-time-out / noise-closing Open). */
void BL_TurnOff(void);
/* Once 500 ms main-cycle: countdown BL time, subsidence. */
void BL_Poll(uint32_t now_ms);
/* Reaction to noise change (BL SQL mode: Off/On/Open). */
void BL_OnSquelch(bool open);

uint8_t BL_GetMax(void);
void BL_SetMax(uint8_t level);
uint8_t BL_GetMin(void);
void BL_SetMin(uint8_t level);

uint8_t BL_GetTime(void);
void BL_SetTime(uint8_t idx);
const char *BL_TimeName(uint8_t idx);

uint8_t BL_GetSqlMode(void);
void BL_SetSqlMode(uint8_t mode);
const char *BL_SqlModeName(uint8_t mode);

/* Diagnostics for the console. */
void BL_Print(void);

#endif /* end of include guard: APP_BACKLIGHT_H */
