#include "power.h"
#include "clk.h"
#include "debug.h"
#include "uart.h"

static uint32_t irq_save(void) {
  uint32_t p;
  __asm volatile("mrs %0, primask" : "=r"(p));
  __asm volatile("cpsid i");
  return p;
}

static void irq_restore(uint32_t p) {
  __asm volatile("msr primask, %0" ::"r"(p));
}

bool POWER_DpllOff(void) {
  if (ClkModuleClkSelGet() == 0u)
    return true;

  /* BuartInit() upon DPLL divider 96 MHz. Please. 230400: divider
   * It's half the size., and after the transition RC48 (~48 MHz) line
   * will remain 115200. Calibration RC (ClkUseOsc32kCheckRc48m/
   * RC48MHzTrimBy1MHz) touchlessly — It hangs on this iron.. */
  BuartInit(230400, 8, 0, 1);

  /* Interrupts turned off during source change: between switch and div1
   * the nucleus runs short on RC48/2, and timers can't be ticked with another
   * divider. After div1 again 48 MHz. */
  uint32_t pm = irq_save();
  ClkSwitchDpllToRc(); /* FSHC -> sysclk, DPLL switched off */
  ClkModuleDivSet(1u);
  ClkDpllClose();
  irq_restore(pm);

  debug_rx_init();

  if (ClkModuleClkSelGet() != 0u) {
    /* Switching failed — return 115200 upon DPLL. */
    BuartInit(115200, 8, 0, 1);
    debug_rx_init();
    return false;
  }
  return true;
}
