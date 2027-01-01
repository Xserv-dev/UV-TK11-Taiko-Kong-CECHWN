#ifndef __POWER_H__
#define __POWER_H__

#include "type.h"

/* Transfer the core with DPLL on RC48 MHz pay off DPLL.
 * The divisor is dropped into 1, if SysTick/UART/SPI stayed 48 MHz.
 * Returns. true, if, after switching, selected RC. */
bool POWER_DpllOff(void);

#endif
