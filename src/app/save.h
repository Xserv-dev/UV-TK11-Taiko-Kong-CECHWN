#ifndef APP_SAVE_H
#define APP_SAVE_H

#include "radio.h"
#include "type.h"

/* Delayed recording after last change — how SETTINGS_MarkDirty/
 * RADIO_CheckAndSaveVFO into k1-fw (1 c, 2 for VFO). There's one here.
 * general: All state is written in one block.. Records are being written to the sector
 * along 64 byte; erase — only when the sector (4 KB, ~64 record) full. */
#define SAVE_DELAY_MS 1000u

/* All right., feed-off. Torch and sql_open persist:
 * lantern must be extinguished at start, noisemaker — path-state. */
typedef struct {
  uint8_t contrast;
  uint8_t bl_max; /* BL max, 0..BL_MAX_LEVEL */
  uint8_t bl_min; /* BL min, 0..BL_MAX_LEVEL */
  uint8_t bl_time;
  uint8_t bl_sql;
  uint8_t rssi_updates;
  uint8_t multiwatch;

  uint8_t scan_need;
  uint8_t scan_noise;
  uint8_t scan_glitch;
  uint8_t scan_margin;

  uint32_t scan_dwell;
  uint32_t scan_confirm;

  Vfo vfo[2];
  uint8_t active_vfo;
  uint8_t tx_mode; /* consumes a zeroed byte of the v2 tail padding */
} SaveData;

void SAVE_Init(void);
bool SAVE_Load(SaveData *out);
void SAVE_Cancel(void);
void SAVE_MarkDirty(void);
void SAVE_Poll(uint32_t now);
void SAVE_Now(void);

/* Console: storehouse, record, dump. */
void SAVE_Info(void);
void SAVE_Test(void);
void SAVE_Print(void);

#endif /* end of include guard: APP_SAVE_H */
