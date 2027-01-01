#include "type.h"

#include "clk.h"
#include "debug.h"
#include "gpio.h"
#include "misc.h"
#include "uart.h"
#include <string.h>

/*
 * Debugging. UART on BUART, TX = A25 (variant 1).
 * The cable is clinging to A25 (centimeter. AGENTS.md). RX = A24 (variant 1), only
 * fullness — one-way exit.
 *
 * Important.: BuartInit() incorporate? No. — plug-in.
 * The speed is considered to be inside the current klok.-regime (RC48M ~48 MHz).
 */
void debug_init(void) {
  ClkModuleEn(BUART_CLK_EN);
  ClkModuleGateEn(GPIO_CLK_GATE_EN);

  GpioBuartTxIoConfig(1); /* TX: A25 */
  GpioBuartRxIoConfig(1); /* RX: A24 */

  BuartInit(115200, 8, 0, 1);

  /* Only transmission: Turn off the reception and RX-interruption, noise
     floating RX never fired BUART_Handler. */
  BuartIOctl(UART_IOCTL_RXINT_SET, 0);
  BuartIOctl(UART_IOCTL_DISENRX_SET, 0);
}

/* Teams.. keyboard_init() return A24 into GPIO (keep out
 * divider PTT), therefore RX We turn it back on.. Reception. — survey
 * FIFO, no interruption. */
void debug_rx_init(void) {
  GpioBuartRxIoConfig(1);
  BuartIOctl(UART_IOCTL_RX_ERR_INT_SET, 0);
  BuartIOctl(UART_IOCTL_RXINT_SET, 0);
  BuartIOctl(UART_IOCTL_RXFIFO_CLR, 0);
  BuartIOctl(UART_IOCTL_DISENRX_SET, 1);
}

/* -1 — byte gone (non-blocking). */
int debug_getc(void) {
  uint8_t c;
  if (BuartRecv(&c, 1, 0) == 1)
    return (int)c;
  return -1;
}

void debug_print(const char *s) { BuartSend((uint8_t *)s, strlen(s)); }

void debug_println(const char *s) {
  debug_print(s);
  BuartSend((uint8_t *)"\r\n", 2);
}

void debug_putc(char c) { BuartSend((uint8_t *)&c, 1); }

/* Compact output of numbers without printf: UART-console is significantly cheaper in code. */
void debug_u32(uint32_t v) {
  char b[10];
  uint8_t n = 0;
  if (!v)
    b[n++] = '0';
  while (v) {
    b[n++] = (char)('0' + v % 10u);
    v /= 10u;
  }
  while (n)
    debug_putc(b[--n]);
}

/* Unit frequency 10 Hz how "433.50000". */
void debug_f10(uint32_t f) {
  char d[5];
  uint32_t fr = f % MHZ;
  debug_u32(f / MHZ);
  debug_putc('.');
  for (uint8_t i = 5u; i; i--) {
    d[i - 1u] = (char)('0' + fr % 10u);
    fr /= 10u;
  }
  BuartSend((uint8_t *)d, 5);
}

void debug_hex(const char *label, uint32_t val) {
  const char hex[] = "0123456789ABCDEF";
  char buf[12] = "0x";
  for (int i = 7; i >= 0; i--)
    buf[2 + (7 - i)] = hex[(val >> (i * 4)) & 0xF];
  buf[10] = '\0';
  debug_print(label);
  debug_print(": ");
  debug_println(buf);
}
