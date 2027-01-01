#include "rxled.h"

#include "gpio.h"

#define RXLED_PIN GPIOC13
#define TXLED_PIN GPIOC12
#define STATUS_LED_ON_LEVEL 1

static bool s_rx_on;
static bool s_tx_on;

static void drive(uint32_t pin, bool on) {
  GpioClrRegBits(GPIO_C_IE, pin);
  GpioSetRegBits(GPIO_C_OE, pin);
  GpioClrRegBits(GPIO_C_OUTDS, pin);
#if STATUS_LED_ON_LEVEL
  if (on)
    GpioSetRegBits(GPIO_C_OUT, pin);
  else
    GpioClrRegBits(GPIO_C_OUT, pin);
#else
  if (on)
    GpioClrRegBits(GPIO_C_OUT, pin);
  else
    GpioSetRegBits(GPIO_C_OUT, pin);
#endif
}

void RXLED_Init(void) {
  drive(RXLED_PIN, false);
  drive(TXLED_PIN, false);
  s_rx_on = false;
  s_tx_on = false;
}

void RXLED_Set(bool on) {
  if (on == s_rx_on)
    return;
  s_rx_on = on;
  if (!s_tx_on)
    drive(RXLED_PIN, on);
}

void RXLED_SetTx(bool on) {
  if (on == s_tx_on)
    return;
  s_tx_on = on;
  drive(TXLED_PIN, on);
  drive(RXLED_PIN, !on && s_rx_on);
}
