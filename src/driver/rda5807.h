#ifndef __RDA5807_H__
#define __RDA5807_H__

#include "type.h"

/* RDA5807M — FM-receiver 87..108 MHz keyboard
 * KEY_OUT1/KEY_OUT2 (SCL=B9, SDA=B8, both with external lifts 10K). */
#define RDA5807_F10_MIN (87u * 100000u)
#define RDA5807_F10_MAX (108u * 100000u)

/* Set up lines, chip out (After resetting the MK, it could have stayed on.).
 * Returns. true, if the chip answered ACK. */
bool RDA5807_Init(void);
/* Turn on (if necessary), tune in f10 (unit 10 Hz). */
bool RDA5807_Play(uint32_t f10, bool mute);
/* Power off, gateway high-Z. */
void RDA5807_Sleep(void);
/* Is it sounding?: chip on and off DMUTE (gateway AUDIO_PA_EN). */
bool RDA5807_AudioActive(void);
/* Read the status (reg0A/reg0B): ST/STC and RSSI/FM_TRUE. */
bool RDA5807_ReadStatus(uint16_t *reg0a, uint16_t *reg0b);
/* Diagnostics: register (for UART-console). */
bool RDA5807_ReadReg(uint8_t reg, uint16_t *value);
/* Diagnostics: register (for UART-console). */
bool RDA5807_WriteReg(uint8_t reg, uint16_t value);
/* RSSI 0..127 or 0xFFFF, if the chip didn't respond. */
uint16_t RDA5807_Rssi(void);

#endif /* __RDA5807_H__ */
