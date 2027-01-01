#ifndef APP_SETTINGS_H
#define APP_SETTINGS_H

#include "../driver/keyboard.h"
#include "type.h"

/* Main menu (analogue Settings from k1-fw) reception TK11.
 * Values are stored in profile modules (radio/scan/torch/st7565), itself
 * The menu only reads and changes them.. */
void SETTINGS_Init(void);
uint8_t SETTINGS_Contrast(void);

void SETTINGS_Open(void);
void SETTINGS_Close(void);
bool SETTINGS_Active(void);
void SETTINGS_HandleKey(KEY_Code_t key, KEY_State_t event);
void SETTINGS_Render(void);

#endif /* end of include guard: APP_SETTINGS_H */
