#ifndef ANALYSERMENU_H
#define ANALYSERMENU_H

#include "../driver/keyboard.h"
#include "type.h"

void ANALYSERMENU_Draw(void);
bool ANALYSERMENU_Key(KEY_Code_t key, KEY_State_t state);

/* Open./lock up. Returns. true, If the menu is now open. */
bool ANALYSERMENU_Toggle(void);
bool ANALYSERMENU_IsActive(void);

/* Which chip to read on/register (sensor). */
void ANALYSERMENU_SetReceiver(uint8_t rx);

int16_t ANALYSERMENU_GetDbmMin(void);
int16_t ANALYSERMENU_GetDbmMax(void);
void ANALYSERMENU_SetDbmMin(int16_t dbmMin);
void ANALYSERMENU_SetDbmMax(int16_t dbmMax);

#endif /* end of include guard: ANALYSERMENU_H */
