#include "audio_rx.h"

#ifdef CECHWN_EMULATOR_AUDIO
#define AUDIO_EMULATOR_CONTROL_ADDR 0x400FE000u
#define AUDIO_EMULATOR_COUNT_ADDR 0x400FE004u
#define AUDIO_EMULATOR_SAMPLE_ADDR 0x400FE008u
#define AUDIO_EMULATOR_REG(addr) (*(volatile uint32_t *)(addr))
#else
#include "audio_adc.h"
#include "dac.h"
#include "pmem.h"
#include "../driver/debug.h"

#define AUDIO_ADC_NORMAL_MODE 0u
#define AUDIO_ADC_PMEM_ADDR 0u
#define AUDIO_ADC_PMEM_SIZE PMEM_OFIFO_MAX_LENGTH
#define AUDIO_ADC_READ_MAX 512u
#endif

#define AUDIO_ADC_DECIMATE 5u

#ifndef CECHWN_EMULATOR_AUDIO
static int16_t s_adc[AUDIO_ADC_READ_MAX];
#endif
static int32_t s_sum;
static uint8_t s_decimate_count;
static bool s_active;

bool AUDIO_RX_Start(uint8_t vfo) {
  if (vfo > 1u)
    return false;

  AUDIO_RX_Stop();
#ifdef CECHWN_EMULATOR_AUDIO
  s_sum = 0;
  s_decimate_count = 0;
  s_active = true;
  AUDIO_EMULATOR_REG(AUDIO_EMULATOR_CONTROL_ADDR) = 1u | ((uint32_t)vfo << 1);
  return true;
#else
  Adc48KDac8KSampleRateSet(AUDIO_ADC_NORMAL_MODE);
  CodecAdcAnaInit();
  const uint16_t channel =
      vfo == 0u ? ADC_CH_FM1_L : ADC_CH_FM2_L;
  if (!CodecAdcChannelSel(channel)) {
    debug_println("[audio] channel select failed");
    CodecAdcAnaDeInit();
    return false;
  }

  CodecAdcFmGainConfig(0x10u, 0x10u);
  AdcVolumeSet(0x0FFFu, 0x0FFFu);
  AdcPmemWriteDis();
  if (!AdcConfig(AUDIO_ADC_NORMAL_MODE) ||
      !AdcToPmem(AUDIO_ADC_NORMAL_MODE, AUDIO_ADC_PMEM_ADDR,
                 AUDIO_ADC_PMEM_SIZE)) {
    debug_println("[audio] ADC capture setup failed");
    AdcClose();
    CodecAdcAnaDeInit();
    PmemDataPathClose(PMEM_ADC_MIX_PATH);
    return false;
  }

  s_sum = 0;
  s_decimate_count = 0;
  AdcPmemWriteDis();
  AdcPmemWriteEn();
  s_active = true;
  return true;
#endif
}

void AUDIO_RX_Stop(void) {
  if (!s_active)
    return;

#ifdef CECHWN_EMULATOR_AUDIO
  AUDIO_EMULATOR_REG(AUDIO_EMULATOR_CONTROL_ADDR) = 0;
#else
  AdcPmemWriteDis();
  AdcClose();
  CodecAdcAnaDeInit();
  PmemDataPathClose(PMEM_ADC_MIX_PATH);
#endif
  s_active = false;
  s_sum = 0;
  s_decimate_count = 0;
}

uint16_t AUDIO_RX_Read(uint16_t *samples, uint16_t capacity) {
  if (!s_active || !samples || !capacity)
    return 0;

#ifdef CECHWN_EMULATOR_AUDIO
  uint32_t available = AUDIO_EMULATOR_REG(AUDIO_EMULATOR_COUNT_ADDR);
  uint32_t max_input = (uint32_t)capacity * AUDIO_ADC_DECIMATE;
  if (available > max_input)
    available = max_input;

  uint16_t out = 0;
  for (uint32_t i = 0; i < available && out < capacity; i++) {
    s_sum += (int16_t)(AUDIO_EMULATOR_REG(AUDIO_EMULATOR_SAMPLE_ADDR) & 0xFFFFu);
    if (++s_decimate_count != AUDIO_ADC_DECIMATE)
      continue;

    int32_t value = (s_sum / (int32_t)AUDIO_ADC_DECIMATE) >> 4;
    if (value > 2047)
      value = 2047;
    else if (value < -2048)
      value = -2048;
    samples[out++] = (uint16_t)(2048 + value);
    s_sum = 0;
    s_decimate_count = 0;
  }
  return out;
#else
  uint32_t remaining = AdcPmemPcmRemainLenGet();
  if (remaining > AUDIO_ADC_READ_MAX)
    remaining = AUDIO_ADC_READ_MAX;
  if (!remaining)
    return 0;

  uint32_t read = AdcPcmDataRead((uint8_t *)s_adc, remaining, 0x01u);
  if (read > remaining) {
    debug_println("[audio] invalid PMEM read count");
    AUDIO_RX_Stop();
    return 0;
  }

  uint16_t out = 0;
  for (uint32_t i = 0; i < read; i++) {
    s_sum += s_adc[i];
    if (++s_decimate_count != AUDIO_ADC_DECIMATE)
      continue;

    int32_t value = (s_sum / (int32_t)AUDIO_ADC_DECIMATE) >> 4;
    if (value > 2047)
      value = 2047;
    else if (value < -2048)
      value = -2048;
    if (out < capacity)
      samples[out++] = (uint16_t)(2048 + value);
    s_sum = 0;
    s_decimate_count = 0;
  }
  return out;
#endif
}

bool AUDIO_RX_Active(void) { return s_active; }
