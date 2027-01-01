#ifndef APP_HFSCAN_H
#define APP_HFSCAN_H

#include "../driver/keyboard.h"
#include "type.h"

/* Scanner. HF-broadcasting (lengthy 0 into VFO): broadcast
 * 120n..16m through upconverter, collects the stations found in the list and gives
 * switch over LEFT/RIGHT. */
bool HFSCAN_Start(void);
void HFSCAN_Stop(void);
/* Leave the current (or chosen) frequency VFO go out. */
void HFSCAN_Capture(void);
bool HFSCAN_IsActive(void);
void HFSCAN_Update(void);
bool HFSCAN_TakeDirty(void);
void HFSCAN_HandleKey(KEY_Code_t key, KEY_State_t event);
void HFSCAN_Render(void);
void HFSCAN_PrintState(void);
void HFSCAN_PrintMarks(void);
/* Measurement of a particular frequency by the same easy method, scan (debug). */
void HFSCAN_Probe(uint32_t f10);
/* Thread SNR (REG_0x61): The candidate must be above the noise minimum.
 * stripe margin and not below the absolute minimum. */
void HFSCAN_SetSnrMargin(uint8_t margin);
uint8_t HFSCAN_SnrMargin(void);
void HFSCAN_SetSnrMin(uint8_t value);
uint8_t HFSCAN_SnrMin(void);
/* Pause after restructuring RX1 premeasuring, ms. Little. -> SNR/RSSI may
 * mirror (station «leaving» step up). */
void HFSCAN_SetSettle(uint16_t ms);
uint16_t HFSCAN_Settle(void);

#endif /* APP_HFSCAN_H */
