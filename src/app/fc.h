#ifndef APP_FC_H
#define APP_FC_H

#include "../driver/keyboard.h"
#include "type.h"

/* FC — frequency-meter BK4819 (REG_32) split
 * work between two different chips:
 *   RX0 = U201 BK4829 (REG_00=0x4829) — radiometer
 *        (SetScanFrequency + EnableFrequencyScanEx2), like k1-fw;
 *   RX1 = U200 BK4819N (REG_00=0x4839) — confirmation and listening.
 * Nana 0x4839 scan-counter-engine (REG_0D bit15 remains 1),
 * So the second receiver doesn't count the frequency., independently verify
 * found: And then you tune in and compare it. RSSI retrofitted +200 kHz.
 * Confirmed candidate (REQUIRED_HITS lineage
 * HIT_TOL) stops, RX1 listening to the station
 * (noise/glitch), find loot. Missing signal — counter
 * cocking. The result (binding, short 4) rounded
 * step-by-step. */

bool FC_Start(void);
void FC_Stop(void);
bool FC_IsActive(void);

void FC_Update(void);
bool FC_TakeDirty(void);
void FC_HandleKey(KEY_Code_t key, KEY_State_t event);
void FC_Render(void);

/* Diagnosis of the state of the counter in UART (team `fc`). */
void FC_PrintState(void);

/* Debugging the meter: initialization RX0 his LO. */
void FC_SetMode(uint8_t mode);
void FC_SetLo(uint32_t f10);
void FC_SetFilter(uint8_t filter);
void FC_SetHz(uint16_t hz);

#endif /* APP_FC_H */
