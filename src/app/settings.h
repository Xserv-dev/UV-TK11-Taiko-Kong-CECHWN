#ifndef APP_SETTINGS_H
#define APP_SETTINGS_H

#include "../driver/keyboard.h"
#include "type.h"

typedef enum {
  SETTINGS_BATTXT_NONE,
  SETTINGS_BATTXT_PERCENT,
  SETTINGS_BATTXT_VOLTAGE,
} SettingsBatteryTextMode;

typedef enum {
  SETTINGS_PONMSG_NONE,
  SETTINGS_PONMSG_LOGO,
  SETTINGS_PONMSG_VOLTAGE,
  SETTINGS_PONMSG_ALL,
} SettingsPowerOnMessage;

/* Главное меню (аналог Settings из k1-fw) для приёмной части TK11.
 * Значения хранятся в профильных модулях (radio/scan/torch/st7565), само
 * меню только читает и меняет их. */
void SETTINGS_Init(void);
uint8_t SETTINGS_Contrast(void);
SettingsBatteryTextMode SETTINGS_BatteryTextModeGet(void);
SettingsPowerOnMessage SETTINGS_PowerOnMessageGet(void);
void SETTINGS_ChangePowerOnMessage(bool up);
uint8_t SETTINGS_FontVariantGet(void);
void SETTINGS_ChangeFontVariant(bool up);
bool SETTINGS_DisplayInverted(void);
uint32_t SETTINGS_GetFilterBound(void);

void SETTINGS_Open(void);
void SETTINGS_OpenAppMenu(void);
void SETTINGS_Close(void);
bool SETTINGS_Active(void);
void SETTINGS_HandleKey(KEY_Code_t key, KEY_State_t event);
void SETTINGS_Render(void);

#endif /* end of include guard: APP_SETTINGS_H */
