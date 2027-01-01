#ifndef __BATTERY_H__
#define __BATTERY_H__

#include <stdint.h>

/* Battery 2S Li-ion (7.2 In) divisor B25 (ADC-channel 8).
 * gBatteryVoltage — unit 10 mV (720 = 7.20 In), like k1-fw. */
extern uint16_t gBatteryVoltage;
extern uint8_t gBatteryPercent;

void BATTERY_Init(void);
void BATTERY_Update(void);

/* Raw voltage on the pin (mV) — calibration/diagnosis. */
uint16_t BATTERY_RawMv(void);

/* Calibration by reference: adjust the ratio, current
 * packet tension coincided with target_mv (for example 7800). */
void BATTERY_Calibrate(uint32_t target_mv);
uint16_t BATTERY_Calibration(void);

uint8_t BATTERY_VoltsToPercent(uint16_t v10mv);

#endif /* end of include guard: __BATTERY_H__ */
