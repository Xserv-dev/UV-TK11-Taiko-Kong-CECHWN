#ifndef APP_RXLED_H
#define APP_RXLED_H

#include "type.h"

/* The dual-color status LED uses GPIOC13 for RX green and GPIOC12 for TX red.
 * TORCH_Init releases C12/C13/C14 from the SW function before this is called. */
void RXLED_Init(void);
void RXLED_Set(bool on);
void RXLED_SetTx(bool on);

#endif /* APP_RXLED_H */
