#ifndef APP_TORCH_H
#define APP_TORCH_H

#include "type.h"

/* Lantern: white LED through Q401, management — GPIOC14 (pin 3, net LED).
 * By default, the pin is pulled up, So at the start, it's clearly going away.. */
void TORCH_Init(void);
void TORCH_Set(bool on);
bool TORCH_Toggle(void);
bool TORCH_IsOn(void);

#endif /* APP_TORCH_H */
