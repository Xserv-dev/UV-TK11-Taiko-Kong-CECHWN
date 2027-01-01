#ifndef APP_SCAN_H
#define APP_SCAN_H

#include "../driver/keyboard.h"
#include "type.h"

/* Multi-band scanner: channels of all selected ranges are divided between
 * RX0/A and RX1/B consecutively (v, v+2, ...), So both paths are evenly loaded.
 * irrespective of the number of ranges. */
bool SCAN_Start(void);
void SCAN_Stop(void);
void SCAN_Capture(void);
bool SCAN_IsActive(void);
/* Active scanner or range list editor (keyboard). */
bool SCAN_UiActive(void);
void SCAN_OpenSelector(void);
void SCAN_Update(void);
/* true, if the noise level has changed/retention — need immediate redraw. */
bool SCAN_TakeDirty(void);
void SCAN_HandleKey(KEY_Code_t key, KEY_State_t event);
void SCAN_Render(void);

/* Tuning scanner (from UART-console): frequency, pause
 * confirmation, stockpile RSSI over the floating threshold and the supply of noise
 * float-noise. */
uint32_t SCAN_Dwell(void);
uint32_t SCAN_Confirm(void);
uint16_t SCAN_Margin(void);
uint8_t SCAN_NoiseMargin(void);
uint8_t SCAN_GlitchMax(void);
uint8_t SCAN_ConfirmNeed(void);
void SCAN_SetDwell(uint32_t us);
void SCAN_SetConfirm(uint32_t ms);
void SCAN_SetMargin(uint16_t m);
void SCAN_SetNoiseMargin(uint8_t m);
void SCAN_SetGlitchMax(uint8_t m);
void SCAN_SetConfirmNeed(uint8_t n);
/* Diagnosis of scanner status in UART (team `p`). */
void SCAN_PrintState(void);

#endif /* APP_SCAN_H */
