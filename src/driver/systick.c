#include "systick.h"

#define SYST_CSR (*(volatile uint32_t *)0xE000E010)
#define SYST_RVR (*(volatile uint32_t *)0xE000E014)
#define SYST_CVR (*(volatile uint32_t *)0xE000E018)

static volatile uint32_t ms_ticks __attribute__((section(".critical"))) = 0;

/* Same tic you need. SDK-timeout (timeout.o): TimeOutSet/IsTimeOut
   read gSysTick, incremental weak-function systick_interrupt.
   Without that timeout, sort of. ClkUseOsc32kCheckRc48m never expire. */
extern void systick_interrupt(void) __attribute__((weak));

void SysTick_Handler(void) {
  ms_ticks++;
  if (systick_interrupt)
    systick_interrupt();
}

uint32_t systick_ms(void) { return ms_ticks; }

void delay_ms(uint32_t ms) {
  uint32_t start = ms_ticks;
  while ((ms_ticks - start) < ms)
    ;
}

void systick_init(void) {
  /* .critical — NOLOAD and Reset_Handler It doesn't reset., therefore ms_ticks later
   * cold-start (after soft reset) rubbish/past
   * firmware. Absolute species comparisons `now - 0` from-they break:
   * bitwise 31 negative, and, for example,
   * Periodic scanning does not work.. Counter. — ours, his
   * You can and should start from scratch.. */
  ms_ticks = 0;
  SYST_RVR = 48000 - 1; /* 48MHz system clock (96M / 2) */
  SYST_CVR = 0;
  SYST_CSR = 0x7;
}
