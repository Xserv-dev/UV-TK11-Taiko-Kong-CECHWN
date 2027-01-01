#include "battery.h"
#include "adc.h"
#include <stdint.h>

/* B25 = ADC_CHANNEL_B25. It's a knot on the board. VBATSEN/FLASH_CS: divider
 * SB -> R408 100K -> pin -> R409 20K -> GND, t.her. pin SB/6.
 *
 * Pin common FLASH_CS, So we keep it in analog mode. (high-Z):
 * external divider sets the level, We don't pull anything outside.. Working
 * NOR-flash drive goes on a separate tire FSH (ROM-routine SpiFlash*), pin
 * she does not participate.
 *
 * Absolute dimension (mV) regardless VDD33 calibration
 * SAR ADC along LDOIN — centimeter. SarAdcLdoinVolInit() into BATTERY_Init(). */
#define BAT_DIV_TOP 100000u /* R408 */
#define BAT_DIV_BOT 20000u  /* R409 */

/* Discharge curve 2S Li-ion (7.2 In), unit — 10 mV, like k1-fw
 * (BAT_2200): full 8.40 To the empty 6.00 In, linear interpolation. */
static const uint16_t VOLT2PCT[][2] = {
    {840, 100}, {800, 90}, {784, 80}, {768, 70}, {756, 60}, {748, 50},
    {742, 40},  {738, 30}, {732, 20}, {720, 10}, {600, 0},
};
#define VOLT2PCT_N (sizeof(VOLT2PCT) / sizeof(VOLT2PCT[0]))

uint16_t gBatteryVoltage = 0;
uint8_t gBatteryPercent = 0;

/* Calibration of this copy by reference 7.05 In (pin ≈1166 mV):
 * 1166*6 = 6996 mV packet, 7050/6996*1000 ≈ 1008. */
#define BAT_CAL_PERMILLE_DEFAULT 1008u
static uint16_t s_cal_permille = BAT_CAL_PERMILLE_DEFAULT; /* 1000 = modified */
static uint16_t s_avg10 = 0;

uint8_t BATTERY_VoltsToPercent(uint16_t v10mv) {
  for (uint8_t i = 1; i < VOLT2PCT_N; i++) {
    if (v10mv >= VOLT2PCT[i][0]) {
      uint32_t v1 = VOLT2PCT[i - 1][0];
      uint32_t p1 = VOLT2PCT[i - 1][1];
      uint32_t v2 = VOLT2PCT[i][0];
      uint32_t p2 = VOLT2PCT[i][1];
      uint32_t p = p2 + ((uint32_t)(v10mv - v2) * (p1 - p2)) / (v1 - v2);
      return (uint8_t)(p > 100u ? 100u : p);
    }
  }
  return 0;
}

/* Raw voltage on the pin in mV (absolute, calibration LDOIN). */
uint16_t BATTERY_RawMv(void) {
  return SarAdcGetGpioVoltage(ADC_CHANNEL_B25);
}

void BATTERY_Init(void) {
  /* Calibration of reference voltage SAR ADC — absolute
   * battery (SarAdcGetGpioVoltage). Called once.. */
  SarAdcLdoinVolInit();
  /* B25 analogue (high-Z). The divider sets the level. */
  SarAdcGpioSel(ADC_CHANNEL_B25);
  BATTERY_Update();
}

void BATTERY_Update(void) {
  uint32_t pin_mv = BATTERY_RawMv();
  /* pin = SB/6 -> packet = pin * (R408+R409)/R409. Hold it. mV amended,
   * lateral 10 lose 10 mV And the calibration goes away.. */
  uint32_t mv = pin_mv * (BAT_DIV_TOP + BAT_DIV_BOT) / BAT_DIV_BOT;
  mv = mv * s_cal_permille / 1000u;
  uint32_t v10 = (mv + 5u) / 10u;
  if (v10 > 2000u) /* Protection from garbage in the first place mV post-launch */
    v10 = 2000u;

  /* Smoothing as in k1-fw: batAvg -= (batAvg - v)/7. */
  if (s_avg10 == 0)
    s_avg10 = (uint16_t)v10;
  else
    s_avg10 = (uint16_t)((int32_t)s_avg10 +
                         ((int32_t)v10 - (int32_t)s_avg10) / 7);

  gBatteryVoltage = s_avg10;
  gBatteryPercent = BATTERY_VoltsToPercent(s_avg10);
}

void BATTERY_Calibrate(uint32_t target_mv) {
  uint32_t pin_mv = BATTERY_RawMv();
  if (!pin_mv || !target_mv)
    return;
  uint32_t mv = pin_mv * (BAT_DIV_TOP + BAT_DIV_BOT) / BAT_DIV_BOT;
  if (!mv)
    return;
  uint32_t cal = (target_mv * 1000u + mv / 2u) / mv;
  if (cal < 100u || cal > 5000u)
    return;
  s_cal_permille = (uint16_t)cal;
  s_avg10 = 0; /* next update — amended */
  BATTERY_Update();
}

uint16_t BATTERY_Calibration(void) { return s_cal_permille; }
