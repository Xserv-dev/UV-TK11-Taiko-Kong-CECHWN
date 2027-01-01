#include "radio.h"

#include "../driver/bk4819.h"
#include "../driver/debug.h"
#include "../driver/rda5807.h"
#include "../helper/measurements.h"
#include "../driver/systick.h"
#include "delay.h"
#include "gpio.h"
#include "misc.h"
#include "backlight.h"
#include "rxled.h"
#include "save.h"
#include "spi_flash.h"

typedef struct {
  const char *name;
  uint32_t start; /* 10 Hz */
  uint32_t end;   /* 10 Hz, inclusively */
  uint8_t step;   /* index STEP_F10 */
  uint8_t mod;    /* RadioMod default */
  uint8_t bw;     /* BK4819_FilterBandwidth_t default */
} Band;

/* Stock range plan CPS (chn_freq_rang_Items). Used for
 * modulation/step at direct input and range name. Filter
 * Foreground is now selected manually (BAND). */
static const Band BANDS[] = {
    {"SW/MW", 0u, 1800u * KHZ, 3, RADIO_MOD_AM, BK4819_FILTER_BW_6k},
    {"1.8-18M", 1800u * KHZ, 18000u * KHZ, 5, RADIO_MOD_AM,
     BK4819_FILTER_BW_6k},
    {"18-32M", 18u * MHZ, 32u * MHZ, 5, RADIO_MOD_AM, BK4819_FILTER_BW_6k},
    {"32-76M", 32u * MHZ, 76u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    /* FM-broadcasting: 100 kHz — straight-line RDA5807 (band 0). */
    {"76-108M", 76u * MHZ, 108u * MHZ, 13, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"108-136M", 108u * MHZ, 136u * MHZ, 11, RADIO_MOD_AM,
     BK4819_FILTER_BW_12k},
    {"136-174M", 136u * MHZ, 174u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"174-350M", 174u * MHZ, 350u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"350-400M", 350u * MHZ, 400u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"400-470M", 400u * MHZ, 470u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"470-580M", 470u * MHZ, 580u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"580-760M", 580u * MHZ, 760u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"760-1000M", 760u * MHZ, 1000u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
    {"1000-1300M", 1000u * MHZ, 1300u * MHZ, 11, RADIO_MOD_FM,
     BK4819_FILTER_BW_12k},
};

#define BAND_COUNT ((uint8_t)ARRAY_SIZE(BANDS))
#define F10_MIN 0u
#define F10_MAX (1300u * MHZ)

static const uint32_t STEP_F10[] = {2,     5,     50,    100,   250,
                                    500,   625,   833,   900,   1000,
                                    1250,  2500,  5000,  10000, 50000};
static const char *const STEP_NAMES[] = {
    "20Hz", "50Hz", "500Hz", "1k",  "2.5k", "5k",  "6.25k", "8.33k",
    "9k",   "10k",  "12.5k", "25k", "50k",  "100k", "500k",
};
#define STEP_COUNT ((uint8_t)ARRAY_SIZE(STEP_F10))

static const char *const MOD_NAMES[RADIO_MOD_COUNT] = {"AM", "FM", "USB",
                                                       "LSB"};
static const char *const BW_NAMES[10] = {"6k",  "7k",  "9k",  "10k", "12k",
                                         "14k", "17k", "20k", "23k", "26k"};
static const char *const FILTER_NAMES[RF_COUNT] = {"SW", "30",  "50", "150",
                                                   "430", "600", "800"};

/* RX0 (VFO A) governs 150/430 (supply RXV + PIN-diodes).
 * RX1 (VFO B) — all filters (SW/MW, 30, 50, 600, 800 + 150/430 PIN). */
static const uint8_t FILTERS_A[] = {RF_150, RF_430};
static const uint8_t FILTERS_B[] = {RF_SW_MW, RF_30,  RF_50, RF_150,
                                    RF_430,   RF_600, RF_800};

Vfo gVfo[2];
uint8_t gActiveVfo;

static uint16_t s_rssi_raw[2];
static uint8_t s_noise_raw[2];
static uint8_t s_glitch_raw[2];
static bool s_rssi_updates = true;
/* Flags of the opening of the noise maker RX (hardware-flag BK4819 REG_0C bit1),
 * how k1-fw RADIO_CheckSquelch — from there are also read in the status line.
 * s_sql_rx[2] fill in RADIO_Poll reading RSSI pathway. */
static bool s_sql_rx[2];
/* Audio by noise maker (how k1-fw RADIO_UpdateSquelch): AF path open, only
 * when UI-noisemaker (sql_open) And the hardware flag. BK4819 openly.
 * s_af_valid — last-state, keep out SPI each
 * survey; drop in radio_apply. */
static bool s_af_valid[2];
static bool s_af_open[2];
/* Monitor (how gMonitorMode into k1-fw): SIDE1/SIDE2 force the opening AF
 * path RX0/RX1 regardless of the hardware flag. sql_open remains
 * «noisemaker», hence/FC/panorama (sql_open=false = mute) not
 * affected. */
static bool s_monitor[2];
/* Multiwatch: false — We only listen to active VFO (deadpan AF,
 * flag sql_open dormant); true — both ways
 * noisemakers. Long time. MENU into VFO. */
static bool s_mw = false;
/* Active. VFO into 87..108 MHz FM serve RDA5807 (his pins share with
 * keyboard), otherwise — BK4819. */
static bool s_rda_active;
/* Active. VFO striped FM-broadcasting: AF his BK suffocate no matter what,
 * succeeded I2C-initialization RDA. Otherwise NAK tyre BK mixer
 * own (curve) FM-demode RDA — whistle/squeak. */
static bool s_rda_band;
/* BK-strip (REG_30=0): active VFO given RDA5807, either
 * inactive tract is not involved in VFO (multiwatch switched off). */
static bool s_bk_off[2];
/* Temporary users of the inactive tract (panorama) hold him
 * included, even multiwatch switched off. */
static uint8_t s_rx_force;
static bool s_tx_active;
static uint8_t s_tx_receiver;
static RadioTxMode s_tx_mode;

/* AUDIO_PA_EN = GPIOC11 (LN4898): Keep it on only when it's on.
 * sound — openly AF at least one BK play RDA5807. */
static bool s_pa_on;

static void audio_pa_set(bool on) {
  if (on == s_pa_on)
    return;
  s_pa_on = on;
  if (on)
    GpioSetRegBits(GPIO_C_OUT, GPIOC11);
  else
    GpioClrRegBits(GPIO_C_OUT, GPIOC11);
}

void RADIO_RefreshAudio(void) {
  bool on = RDA5807_AudioActive();
  for (uint8_t i = 0; i < 2u; i++)
    if (!s_bk_off[i] && s_af_open[i])
      on = true;
  audio_pa_set(on);
}

/* Inclusion/switch off BK fine s0v4 (toggleBK4819):
 *   inclusion — AF DAC/AF, pause, later AUDIO_PA_EN;
 *   shutdown — first AUDIO_PA_EN, pause, later AF DAC/AF.
 * Other than inclusion/shutdown DAC click
 * (noticeably when leaving the scanner, when the path is switched whole). */
#define AUDIO_SETTLE_MS 8u

static void audio_gate_open(uint8_t i, BK4819_AF_Type_t af) {
  bool was_open = s_af_open[i];
  s_af_open[i] = true;
  s_af_valid[i] = true;
  BK4819_SelectReceiver(i);
  if (was_open) {
    /* The track already sounds. — change only the type AF, pauselessly/snapping PA. */
    BK4819_SetAF(af);
    RADIO_RefreshAudio();
    return;
  }
  BK4819_ToggleAFDAC(true);
  BK4819_SetAF(af);
  delay_ms(AUDIO_SETTLE_MS);
  RADIO_RefreshAudio();
}

static void audio_gate_close(uint8_t i) {
  bool was_open = s_af_open[i];
  s_af_open[i] = false;
  s_af_valid[i] = true;
  if (!was_open)
    return;
  /* PA hasim (while DAC alive), Then pause and then
   * silenced AF/DAC — shutdown DAC no longer intensifies. */
  RADIO_RefreshAudio();
  delay_ms(AUDIO_SETTLE_MS);
  BK4819_SelectReceiver(i);
  BK4819_SetAF(BK4819_AF_MUTE);
  BK4819_ToggleAFDAC(false);
}

/* HF/HF upconverter. IF = u32MwSwLoFreq calibrated (flash 0x0A0340),
 * unit 10 Hz; stock initializes its meaning 0x20A760 (21.4 MHz).
 * RX1/BK4819N into TX generate LO = f_HF + IF (PAOUT, pin 17),
 * RX0/BK4829 accept IF. Values removed from open drain firmware. */
#define HF_CAL_ADDR 0x0A0340u
#define HF_IF_DEFAULT (21400u * KHZ)
static uint32_t s_hf_if_f10 = HF_IF_DEFAULT;
static bool s_hf_active;

/* Antenna keys HF (iron-tested): on RX0 needed RF_5VC (bit4) —
 * feed-in RXV→50RXV/30RXV — and 5R_EN (bit2); on RX1 — RF_30EN
 * (bit2, 30RXV IF) and SW/MW (bit4). Outcome: REG_33 = 0x8014 chipboard. */
#define HF_RX0_BITS 0x14u
#define HF_RX1_BITS 0x14u

static void hf_cal_init(void) {
  uint32_t v = 0;
  SpiFlashInfoInit();
  if (SpiFlashRead(HF_CAL_ADDR, (uint8_t *)&v, sizeof(v)) == 0 &&
      v >= 1800000u && v <= 10000000u)
    s_hf_if_f10 = v;
  debug_hex("[hf] if_f10", s_hf_if_f10);
}

#define B(n) (1u << (n))
/* Base REG_33: bit15 default, exits allowed (bit 8..14 = 0).
 * RX0: gpio6 unused -> prohibition (bit14); 5R_EN always on. */
#define RX0_BASE (0xC000u | B(2))
#define RX1_BASE (0x8000u)

static uint16_t rx0_bits(void) {
  /* RF_5VC (bit4) and 5R_EN (bit2) feed the common antenna path RXV, therefore
   * keep them always. Own PIN-diodes/5UC keys RX1 — only
   * chip-on (REG_30 != 0), lateral
   * burn PIN-diodes. */
  uint16_t v = (uint16_t)(RX0_BASE | B(4));
  bool on0 = !s_bk_off[0];
  bool on1 = !s_bk_off[1];

  if (on0) {
    if (gVfo[0].filter == RF_150)
      v |= B(5); /* 150_RF1 */
    if (gVfo[0].filter == RF_430)
      v |= B(3) | B(0); /* RF_5UC + 430_RF1 */
  }

  /* Nutrition of varicapine filters RX1 (VFO B) goes RX0. */
  if (on1 && gVfo[1].filter == RF_430)
    v |= B(3); /* RF_5UC; RF_5VC already */

  return v;
}

static uint16_t rx1_bits(void) {
  uint16_t v = RX1_BASE;
  if (s_bk_off[1])
    return v; /* strip — his PIN-No diodes needed */

  switch (gVfo[1].filter) {
  case RF_SW_MW:
    v |= B(4);
    break;
  case RF_30:
    v |= B(2);
    break;
  case RF_50:
    v |= B(0);
    break;
  case RF_150:
    v |= B(5); /* 150_RF2 */
    break;
  case RF_430:
    v |= B(6); /* 430_RF2 */
    break;
  case RF_600:
    v |= B(1);
    break;
  case RF_800:
    v |= B(3);
    break;
  default:
    break;
  }
  return v;
}

static int8_t band_for_freq(uint32_t f10) {
  for (uint8_t i = 0; i < BAND_COUNT; i++) {
    uint32_t end = BANDS[i].end;
    bool last = (i == BAND_COUNT - 1u);
    if (f10 >= BANDS[i].start && (f10 < end || (last && f10 <= end)))
      return (int8_t)i;
  }
  return -1;
}

/* Last recorded state REG_33 chipwise: range keys change
 * rarely, Therefore, it is not necessary to write them for each restructuring.. */
static uint16_t s_fe_bits[2];
static bool s_fe_valid;

static void apply_frontend(void) {
  uint16_t bits[2] = {rx0_bits(), rx1_bits()};

  if (!s_fe_valid || s_fe_bits[0] != bits[0]) {
    BK4819_SelectReceiver(0);
    BK4819_WriteRegister(BK4819_REG_33, bits[0]);
  }
  if (!s_fe_valid || s_fe_bits[1] != bits[1]) {
    BK4819_SelectReceiver(1);
    BK4819_WriteRegister(BK4819_REG_33, bits[1]);
  }
  s_fe_bits[0] = bits[0];
  s_fe_bits[1] = bits[1];
  s_fe_valid = true;
  BK4819_SelectReceiver(gActiveVfo);
}

static ModulationType driver_mod(uint8_t mod) {
  switch (mod) {
  case RADIO_MOD_AM:
    return MOD_AM;
  case RADIO_MOD_USB:
    return MOD_USB;
  case RADIO_MOD_LSB:
    return MOD_LSB;
  default:
    return MOD_FM;
  }
}

/* Should I? BK-path i: into HF both chips are busy (RX0 — IF, RX1 — heterodyne
 * TX), upon multiwatch — both VFO, otherwise only active and clearly
 * listening SIDE-monitor. Active. BK into FM-broadcasting:
 * replace RDA5807 (LO whistle LO RDA). */
static bool rx_required(uint8_t i) {
  if (s_hf_active)
    return true;
  if (s_rda_band && i == gActiveVfo)
    return false;
  if (s_rx_force & (uint8_t)(1u << i))
    return true;
  if (s_mw)
    return true;
  return i == gActiveVfo || s_monitor[i];
}

static void apply_rx(uint8_t i) {
  Vfo *v = &gVfo[i];
  BK4819_SelectReceiver(i);
  /* Inactive tract quenches in sleep (REG_30=0 + REG_37, ~200 uA along reference
   * driver.c), not AF: Otherwise, he continues to consume it. LO
   * common-path. Turn it back on when multiwatch/monitor/panorama. */
  if (!rx_required(i)) {
    if (!s_bk_off[i]) {
      BK4819_Sleep();
      s_bk_off[i] = true;
    }
    s_af_open[i] = false;
    s_af_valid[i] = false;
    return;
  }
  if (s_bk_off[i]) {
    BK4819_RX_TurnOn();
    s_bk_off[i] = false;
    s_af_valid[i] = false;
  }
  BK4819_SetModulation(driver_mod(v->mod));
  BK4819_SetAGC(driver_mod(v->mod) != MOD_AM, v->gain);
  BK4819_SetFilterBandwidth((BK4819_FilterBandwidth_t)v->bw);
  if (!s_monitor[i] && !v->sql_open)
    BK4819_SetAF(BK4819_AF_MUTE);
  BK4819_TuneTo(v->f10, false);
  /* Hardware chip noise maker BK4819 fully k1-fw: type
   * RSSI+noise+glitch (SQ_TYPE_NAMES[0]="RNG"), threshold sql.value=4,
   * open/close delay 1. Flag. REG_0C bit1 readable RADIO_Poll → discovery
   * (RADIO_SquelchOpen), It also opens up. AF (squelch_update_af). */
  BK4819_SquelchType(SQUELCH_RSSI_NOISE_GLITCH);
  BK4819_Squelch(v->sql_value, v->f10, 1u, 1u);
}

static bool is_hf_active(void) {
  int8_t b = band_for_freq(gVfo[gActiveVfo].f10);
  return b == 0 || b == 1;
}

/* HF-path: RX0 = receiver IF, RX1 = heterodyne TX (f + IF).
 * Consistency REG_30/36/37/47/52/7E stock (0xB7FE/0xBA2A). */
static void apply_hf(uint32_t hf_f10) {
  uint32_t lo_f10 = hf_f10 + s_hf_if_f10;
  ModulationType mod = driver_mod(gVfo[gActiveVfo].mod);

  /* RX0: IF. Audio opens by noise making in squelch_update_af().
   * REG_33 = RF_5VC+5R_EN: RF_5VC feed RXV→50RXV/30RXV (keynote ANT1). */
  BK4819_SelectReceiver(0);
  /* Transition from FM-broadcasting (RDA) quench BK whole; returnless
   * into RX (REG_30=0) HF-path remains mute. */
  if (s_bk_off[0])
    BK4819_RX_TurnOn();
  uint16_t hf_rx0 = (uint16_t)(0x8000u | HF_RX0_BITS);
  if (!s_fe_valid || s_fe_bits[0] != hf_rx0) {
    BK4819_WriteRegister(BK4819_REG_33, hf_rx0);
    s_fe_bits[0] = hf_rx0;
  }
  /* It's a drain.: tune → filter IF → modulation (C6C6). */
  BK4819_TuneTo(s_hf_if_f10, false);
  BK4819_SetModulation(mod);
  /* AM-AGC (how k1-fw: SetAGC(mod!=AM, gain)) — load/whistle. */
  BK4819_SetAGC(mod != MOD_AM, gVfo[gActiveVfo].gain);
  /* IF-drain: B672(chip0, index=2) → REG_43=0x205C. */
  BK4819_WriteRegister(BK4819_REG_43, 0x205C);
  /* Noisy RX0 like VHF/UHF: SetModulation() opens AF, therefore
   * gate apply squelch_update_af() later apply_hf. */
  BK4819_SquelchType(SQUELCH_RSSI_NOISE_GLITCH);
  BK4819_Squelch(gVfo[gActiveVfo].sql_value, hf_f10, 1u, 1u);

  /* RX1: LO into TX on f + IF. */
  BK4819_SelectReceiver(1);
  uint16_t hf_rx1 = (uint16_t)(RX1_BASE | HF_RX1_BITS);
  if (!s_fe_valid || s_fe_bits[1] != hf_rx1) {
    BK4819_WriteRegister(BK4819_REG_33, hf_rx1);
    s_fe_bits[1] = hf_rx1;
  }
  BK4819_SetFrequency(lo_f10);
  BK4819_WriteRegister(BK4819_REG_47, 0x6042); /* AF mute */
  BK4819_WriteRegister(BK4819_REG_36, 0x0000);
  BK4819_WriteRegister(0x7E, 0x303E);
  BK4819_WriteRegister(BK4819_REG_52, 0x028F);
  BK4819_WriteRegister(BK4819_REG_37, 0x9D1F);
  BK4819_WriteRegister(BK4819_REG_30, 0x0000);
  BK4819_WriteRegister(BK4819_REG_30, 0xC1FA); /* TX/LO + PA */
  BK4819_WriteRegister(BK4819_REG_36, 0xFFBF); /* PA bias/gain max */

  /* Both tracks are already reconfigured.: sign «BK paid off RDA» no more
   * iron. In cash. REG_33 now HF-keynote. */
  s_bk_off[0] = s_bk_off[1] = false;
  s_fe_valid = true;
}

/* Perestroika HF-analyzer/panorama: RX0 stays IF,
 * RX1-heterodin leaves f + IF. The sound of silence: swipe should not «rustle». */
void RADIO_HfTune(uint32_t f10) {
  if (!s_hf_active)
    return;
  apply_hf(f10);
  BK4819_SelectReceiver(0);
  BK4819_SetAFC(0);
  audio_gate_close(0);
}

/* Easy restructuring HF-scanner: RX0 already IF on AM-demodulator,
 * So we only change the frequency. RX1-heterogene (f + IF). Pulse. VCO-
 * calibration TuneTo mandatory: without PLL stays on
 * calibration and reception disappears. */
void RADIO_HfScanTune(uint32_t f10) {
  if (!s_hf_active)
    return;
  BK4819_SelectReceiver(1);
  BK4819_TuneTo(f10 + s_hf_if_f10, false);
  BK4819_SelectReceiver(0);
}

/* Sound. HF-receiver (RX0/IF) for manual listening in the analyzer. */
void RADIO_HfSetAudio(bool on) {
  if (!s_hf_active)
    return;
  if (on)
    audio_gate_open(0, BK4819_AF_FM);
  else
    audio_gate_close(0);
}

/* Opening audio by sounding (analogue k1-fw RADIO_UpdateSquelch): AF path
 * (active, or both multiwatch) openly, only UI-noisemaker
 * included (sql_open) and hardware flag BK4819 openly (s_sql_rx, REG_0C bit1).
 * In FM-broadcasting RDA Stay out of it. — there AF way. In HF audio
 * noisemaker — on RX0 (IF), RX1 heterodyne TX. */
static void squelch_update_af(void) {
  if (s_rda_active)
    return;
  uint8_t n = s_hf_active ? 1u : 2u;
  bool changed = false;
  for (uint8_t k = 0; k < n; k++) {
    uint8_t i = s_hf_active ? 0u : k;
    /* We listen to the inactive tract only in multiwatch through SIDE-monitor;
     * We don’t touch the chip at all.. */
    if (!s_hf_active && !s_mw && !s_monitor[i] && i != gActiveVfo)
      continue;
    if (s_bk_off[i])
      continue;
    /* sql_open/monitor — pathway, listener; hardware-flag — at
     * chip i (into HF listen RX0, setup — active VFO). */
    uint8_t cfg = s_hf_active ? gActiveVfo : i;
    bool open = s_monitor[cfg] || (gVfo[cfg].sql_open && s_sql_rx[i]);
    if (s_af_valid[i] && s_af_open[i] == open)
      continue;
    if (open)
      audio_gate_open(i, BK4819_AF_FM);
    else
      audio_gate_close(i);
    changed = true;
  }
  if (changed)
    BK4819_SelectReceiver(gActiveVfo);
  RADIO_RefreshAudio();
}

/* Complete adjustment of both paths taking into account HF-regime. */
static void radio_apply(void) {
  if (s_tx_active)
    return;

  /* Manual selection RF-filter: filter always by frequency. */
  gVfo[0].filter = RADIO_ScanFilter(0, gVfo[0].f10);
  gVfo[1].filter = RADIO_ScanFilter(1, gVfo[1].f10);

  Vfo *act = &gVfo[gActiveVfo];
  /* FM-broadcasting 87..108 MHz accept RDA5807 (BK4819 numb). */
  bool want_rda = act->f10 >= RDA5807_F10_MIN &&
                  act->f10 <= RDA5807_F10_MAX && act->mod == RADIO_MOD_FM;
  s_rda_band = want_rda;

  if (is_hf_active()) {
    if (s_rda_active) {
      RDA5807_Sleep();
      s_rda_active = false;
    }
    if (!s_hf_active)
      debug_hex("[hf] lo_f10", act->f10 + s_hf_if_f10);
    apply_hf(act->f10);
    s_hf_active = true;
    /* RX1 — heterodyne TX, He doesn't have his own audio.. */
    s_af_open[1] = false;
    s_af_valid[1] = false;
  } else {
    if (s_hf_active) {
      /* Exit HF: return RX1 from TX reception. */
      BK4819_SelectReceiver(1);
      BK4819_WriteRegister(BK4819_REG_36, 0x0000);
      BK4819_RX_TurnOn();
      s_hf_active = false;
    }
    if (want_rda)
      s_rda_active = RDA5807_Play(act->f10, !act->sql_open);
    else if (s_rda_active) {
      RDA5807_Sleep();
      s_rda_active = false;
    }
    apply_rx(0);
    apply_rx(1);
    /* REG_33 — later apply_rx: The newly-extinguished tracts are already in s_bk_off,
     * and PIN-diodes/food is not included. */
    apply_frontend();
  }
  BK4819_SelectReceiver(gActiveVfo);

  /* AF noiselessly (how k1-fw): open-ended sql_open hardware
   * opening. No multiwatch silencer. Validity dropped
   * and apply now; further RADIO_Poll oversynchronize
   * flag REG_0C. */
  s_af_valid[0] = s_af_valid[1] = false;
  if (!s_mw) {
    uint8_t other = gActiveVfo ^ 1u;
    /* SIDE-Inactive track monitor left open (He turned it on.
     * chip rx_required), shortcut SIDE noiseless. */
    if (!s_monitor[other])
      audio_gate_close(other);
  }
  squelch_update_af();
  RADIO_RefreshAudio();
  BK4819_SelectReceiver(gActiveVfo);
  bool sq_open = RADIO_SquelchOpen(gActiveVfo);
  RXLED_Set(sq_open);
  BL_OnSquelch(sq_open);
}

void RADIO_Init(void) {
  s_rda_active = false;
  s_rda_band = false;
  s_bk_off[0] = s_bk_off[1] = false;
  s_monitor[0] = s_monitor[1] = false;
  s_rx_force = 0;
  RDA5807_Init();

  BK4819_InitReceiver(0);
  BK4819_RX_TurnOn();
  BK4819_InitReceiver(1);
  BK4819_RX_TurnOn();

  hf_cal_init();

  /* VFO A (RX0): 434 MHz, filter 430. */
  gVfo[0].f10 = 434u * MHZ;
  gVfo[0].filter = RF_430;
  gVfo[0].mod = RADIO_MOD_FM;
  gVfo[0].bw = BK4819_FILTER_BW_12k;
  gVfo[0].step = 11;
  gVfo[0].gain = AUTO_GAIN_INDEX;
  gVfo[0].sql_value = 4;
  gVfo[0].sql_open = true;

  /* VFO B (RX1): 145 MHz, filter 150. */
  gVfo[1].f10 = 145u * MHZ;
  gVfo[1].filter = RF_150;
  gVfo[1].mod = RADIO_MOD_FM;
  gVfo[1].bw = BK4819_FILTER_BW_12k;
  gVfo[1].step = 11;
  gVfo[1].gain = AUTO_GAIN_INDEX;
  gVfo[1].sql_value = 4;
  gVfo[1].sql_open = true;

  gActiveVfo = 0;
  RADIO_Apply();
}

void RADIO_Restore(const Vfo *a, const Vfo *b, uint8_t active) {
  gVfo[0] = *a;
  gVfo[1] = *b;
  for (uint8_t i = 0; i < 2u; i++) {
    Vfo *v = &gVfo[i];
    if (v->f10 > F10_MAX)
      v->f10 = (i == 0u) ? 434u * MHZ : 145u * MHZ;
    if (v->mod >= RADIO_MOD_COUNT)
      v->mod = RADIO_MOD_FM;
    if (v->bw >= 10u)
      v->bw = BK4819_FILTER_BW_12k;
    if (v->step >= STEP_COUNT)
      v->step = 11u;
    if (v->gain > 31u)
      v->gain = AUTO_GAIN_INDEX;
    if (v->sql_value > 11u)
      v->sql_value = 4u;
    v->filter = RADIO_ScanFilter(i, v->f10);
    /* sql_open persistence: conventionally VFO noisy (AF
     * feathered REG_0C). false left a sound here
     * plugged-in, though LED/RSSI-bar showed
     * noisemaker. */
    v->sql_open = true;
  }
  gActiveVfo = active < 2u ? active : 0u;
  RADIO_Apply();
}

void RADIO_Apply(void) { radio_apply(); }

void RADIO_Retune(void) { radio_apply(); }

void RADIO_NextStep(int8_t dir) {
  Vfo *v = &gVfo[gActiveVfo];
  int8_t old_band = band_for_freq(v->f10);
  uint32_t step = STEP_F10[v->step];

  bool old_rda_band = s_rda_band;
  bool old_hf = is_hf_active();

  if (dir > 0) {
    if (v->f10 + step > F10_MAX)
      v->f10 = F10_MIN;
    else
      v->f10 += step;
  } else {
    if (v->f10 < F10_MIN + step)
      v->f10 = F10_MAX - ((F10_MAX - F10_MIN) % step);
    else
      v->f10 -= step;
  }

  /* Transition to another range — We take his step by default.
   * (within the range, the step remains selected through V/M). */
  int8_t new_band = band_for_freq(v->f10);
  if (new_band >= 0 && new_band != old_band)
    v->step = BANDS[new_band].step;

  /* Easy restructuring: complete radio_apply() You only need to change the path.
   * (BK/RDA/HF). The foreground filter switches itself RADIO_VfoTune and
   * Only when it really changes. — unrecorded AF/modulation
   * snap. */
  bool new_rda_band = v->f10 >= RDA5807_F10_MIN &&
                      v->f10 <= RDA5807_F10_MAX && v->mod == RADIO_MOD_FM;
  bool new_hf = is_hf_active();
  if (new_rda_band != old_rda_band || new_hf != old_hf) {
    radio_apply();
    SAVE_MarkDirty();
    return;
  }
  if (new_hf) {
    apply_hf(v->f10);
    /* SetModulation(AM) opened AF — return gate. */
    s_af_valid[0] = false;
    squelch_update_af();
  } else if (new_rda_band) {
    s_rda_active = RDA5807_Play(v->f10, !v->sql_open);
    RADIO_RefreshAudio();
  } else {
    RADIO_VfoTune(gActiveVfo, v->f10);
  }
  SAVE_MarkDirty();
}

void RADIO_NextFilter(int8_t dir) {
  const uint8_t *list = gActiveVfo ? FILTERS_B : FILTERS_A;
  uint8_t n = gActiveVfo ? (uint8_t)ARRAY_SIZE(FILTERS_B)
                         : (uint8_t)ARRAY_SIZE(FILTERS_A);
  uint8_t idx = 0;

  for (uint8_t i = 0; i < n; i++) {
    if (list[i] == gVfo[gActiveVfo].filter) {
      idx = i;
      break;
    }
  }
  if (dir > 0)
    idx = (uint8_t)((idx + 1u) % n);
  else
    idx = (uint8_t)((idx + n - 1u) % n);

  gVfo[gActiveVfo].filter = list[idx];
  /* Kwells RX0 influence RX1 (meal RXV), That's why we update both. */
  radio_apply();
  SAVE_MarkDirty();
}

void RADIO_NextMod(void) {
  Vfo *v = &gVfo[gActiveVfo];
  v->mod = (uint8_t)((v->mod + 1u) % RADIO_MOD_COUNT);
  v->bw = (v->mod == RADIO_MOD_AM) ? BK4819_FILTER_BW_6k
                                   : BK4819_FILTER_BW_12k;
  radio_apply();
  SAVE_MarkDirty();
}

void RADIO_NextBandwidth(void) {
  Vfo *v = &gVfo[gActiveVfo];
  v->bw = (uint8_t)((v->bw + 1u) % 10u);
  radio_apply();
  SAVE_MarkDirty();
}

void RADIO_NextStepSize(void) {
  Vfo *v = &gVfo[gActiveVfo];
  v->step = (uint8_t)((v->step + 1u) % STEP_COUNT);
  SAVE_MarkDirty();
}

void RADIO_SetMod(uint8_t mod) {
  if (mod >= RADIO_MOD_COUNT)
    return;
  Vfo *v = &gVfo[gActiveVfo];
  v->mod = mod;
  v->bw = (mod == RADIO_MOD_AM) ? BK4819_FILTER_BW_6k
                                : BK4819_FILTER_BW_12k;
  radio_apply();
  SAVE_MarkDirty();
}

void RADIO_SetBandwidth(uint8_t bw) {
  if (bw >= 10u)
    return;
  gVfo[gActiveVfo].bw = bw;
  radio_apply();
  SAVE_MarkDirty();
}

void RADIO_SetStep(uint8_t step) {
  if (step >= STEP_COUNT)
    return;
  gVfo[gActiveVfo].step = step;
  SAVE_MarkDirty();
}

uint8_t RADIO_SquelchValue(void) { return gVfo[gActiveVfo].sql_value; }

void RADIO_SetSquelchValue(uint8_t v) {
  if (v > 11u)
    v = 11u;
  if (v == gVfo[gActiveVfo].sql_value)
    return;
  gVfo[gActiveVfo].sql_value = v;
  radio_apply();
  SAVE_MarkDirty();
}

uint8_t RADIO_GainIndex(void) { return gVfo[gActiveVfo].gain; }

void RADIO_SetGainIndex(uint8_t idx) {
  if (idx >= 32u)
    return;
  if (idx == gVfo[gActiveVfo].gain)
    return;
  gVfo[gActiveVfo].gain = idx;
  radio_apply();
  SAVE_MarkDirty();
}

void RADIO_NextReceiver(void) {
  gActiveVfo = (uint8_t)(1u - gActiveVfo);
  /* Change of active VFO include/switch off HF-regime. */
  radio_apply();
  SAVE_MarkDirty();
}

void RADIO_ToggleSquelch(uint8_t i) {
  if (i > 1u)
    return;
  /* SIDE1/SIDE2 — monitor: force-discovery AF path (how gMonitorMode into
   * k1-fw), The noise maker is guaranteed to open even without a signal.. */
  s_monitor[i] = !s_monitor[i];
  radio_apply();
}

bool RADIO_TuneTo(uint32_t f10) {
  if (f10 > F10_MAX)
    return false;
  int8_t band = band_for_freq(f10);
  if (band < 0)
    return false;

  Vfo *v = &gVfo[gActiveVfo];
  v->f10 = f10;
  v->mod = BANDS[band].mod;
  v->bw = BANDS[band].bw;
  v->step = BANDS[band].step;
  radio_apply();
  SAVE_MarkDirty();
  return true;
}

RadioTxMode RADIO_TxMode(void) { return s_tx_mode; }

void RADIO_SetTxMode(uint8_t mode) {
  s_tx_mode = mode < RADIO_TX_MODE_COUNT ? (RadioTxMode)mode
                                         : RADIO_TX_MODE_DE_HAM;
}

const char *RADIO_TxModeName(uint8_t mode) {
  static const char *const names[RADIO_TX_MODE_COUNT] = {
      "DE HAM", "PMR446", "Freenet", "Off"};
  return mode < RADIO_TX_MODE_COUNT ? names[mode] : names[RADIO_TX_MODE_DE_HAM];
}

static bool tx_in_range(uint32_t f10, uint32_t low_f10, uint32_t high_f10) {
  const uint32_t guard = 1000u; /* 10 kHz emission guard */
  return f10 >= low_f10 + guard && f10 <= high_f10 - guard;
}

static bool tx_on_channel_grid(uint32_t f10, uint32_t first_f10,
                               uint32_t last_f10) {
  const uint32_t channel_step_f10 = 1250u; /* 12.5 kHz */
  return f10 >= first_f10 && f10 <= last_f10 &&
         (f10 - first_f10) % channel_step_f10 == 0u;
}

bool RADIO_TxFrequencyAllowed(uint32_t f10) {
  switch (s_tx_mode) {
  case RADIO_TX_MODE_DE_HAM:
    return tx_in_range(f10, 28u * MHZ, 297u * (MHZ / 10u)) ||
           tx_in_range(f10, 144u * MHZ, 146u * MHZ) ||
           tx_in_range(f10, 430u * MHZ, 440u * MHZ) ||
           tx_on_channel_grid(f10, 44600625u, 44619375u);
  case RADIO_TX_MODE_PMR446:
    return tx_on_channel_grid(f10, 44600625u, 44619375u);
  case RADIO_TX_MODE_FREENET:
    return tx_on_channel_grid(f10, 14902500u, 14911250u);
  case RADIO_TX_MODE_DISABLED:
  case RADIO_TX_MODE_COUNT:
  default:
    return false;
  }
}

bool RADIO_TxStart(void) {
  if (s_tx_active)
    return true;
  if (gActiveVfo > 1u)
    return false;

  Vfo *v = &gVfo[gActiveVfo];
  if (!RADIO_TxFrequencyAllowed(v->f10) || v->mod != RADIO_MOD_FM)
    return false;

  s_tx_receiver = gActiveVfo;
  if (s_rda_active) {
    RDA5807_Sleep();
    s_rda_active = false;
  }

  audio_gate_close(0);
  audio_gate_close(1);
  RADIO_RefreshAudio();

  if (s_bk_off[0]) {
    BK4819_SelectReceiver(0);
    BK4819_RX_TurnOn();
    s_bk_off[0] = false;
  }
  if (s_bk_off[s_tx_receiver]) {
    BK4819_SelectReceiver(s_tx_receiver);
    BK4819_RX_TurnOn();
    s_bk_off[s_tx_receiver] = false;
  }

  uint8_t saved_filter = gVfo[0].filter;
  gVfo[0].filter = RADIO_ScanFilter(0, v->f10);
  apply_frontend();
  uint16_t tx_gpio = (uint16_t)(rx0_bits() | B(1)); /* 5T_EN */
  gVfo[0].filter = saved_filter;

  uint8_t other = s_tx_receiver ^ 1u;
  if (other != 0u && !s_bk_off[other]) {
    BK4819_SelectReceiver(other);
    BK4819_Sleep();
    s_bk_off[other] = true;
  }

  BK4819_SelectReceiver(s_tx_receiver);
  BK4819_SetAF(BK4819_AF_MUTE);
  BK4819_SetModulation(MOD_FM);
  BK4819_SetFilterBandwidth((BK4819_FilterBandwidth_t)v->bw);
  BK4819_TuneTo(v->f10, false);
  BK4819_PrepareTransmit();
  delay_ms(10);
  /* Bias 0 is the minimum until this board's TX power is calibrated. */
  BK4819_SetupPowerAmplifier(0, v->f10);
  delay_ms(5);

  BK4819_SelectReceiver(0);
  BK4819_WriteRegister(BK4819_REG_33, tx_gpio);
  s_fe_bits[0] = tx_gpio;
  s_fe_valid = true;
  delay_ms(10);
  BK4819_SelectReceiver(s_tx_receiver);

  RXLED_SetTx(true);
  s_tx_active = true;
  return true;
}

void RADIO_TxStop(void) {
  if (!s_tx_active)
    return;

  BK4819_SelectReceiver(0);
  uint16_t rx_gpio = rx0_bits();
  BK4819_WriteRegister(BK4819_REG_33, rx_gpio);
  s_fe_bits[0] = rx_gpio;
  s_fe_valid = true;

  BK4819_SelectReceiver(s_tx_receiver);
  BK4819_WriteRegister(BK4819_REG_36, 0);
  BK4819_TurnsOffTones_TurnsOnRX();
  s_tx_active = false;
  RXLED_SetTx(false);
  radio_apply();
}

bool RADIO_TxActive(void) { return s_tx_active; }

void RADIO_ToggleRssiUpdates(void) {
  s_rssi_updates = !s_rssi_updates;
  SAVE_MarkDirty();
}

void RADIO_SetRssiUpdates(bool on) {
  s_rssi_updates = on;
  SAVE_MarkDirty();
}

bool RADIO_RssiUpdatesEnabled(void) { return s_rssi_updates; }

bool RADIO_MultiwatchOn(void) { return s_mw; }

void RADIO_SetMultiwatch(bool on) {
  if (s_mw == on)
    return;
  s_mw = on;
  radio_apply();
  SAVE_MarkDirty();
}

/* The panorama measures an inactive path when turned off multiwatch: hold
 * switched on, while the screen is open. */
void RADIO_ForceReceiver(uint8_t i, bool on) {
  if (i > 1u)
    return;
  if (on)
    s_rx_force |= (uint8_t)(1u << i);
  else
    s_rx_force &= (uint8_t)~(1u << i);
}

/* Whether the tract is extinguished REG_30 (0 = BK4819_Idle). */
bool RADIO_ReceiverOn(uint8_t i) { return i <= 1u && !s_bk_off[i]; }

uint16_t RADIO_ReceiverReg30(uint8_t i) {
  if (i > 1u)
    return 0;
  BK4819_SelectReceiver(i);
  uint16_t r = BK4819_ReadRegister(BK4819_REG_30);
  BK4819_SelectReceiver(gActiveVfo);
  return r;
}

uint16_t RADIO_ReceiverReg(uint8_t i, uint8_t reg) {
  if (i > 1u)
    return 0;
  BK4819_SelectReceiver(i);
  uint16_t r = BK4819_ReadRegister((BK4819_REGISTER_t)reg);
  BK4819_SelectReceiver(gActiveVfo);
  return r;
}

bool RADIO_PaOn(void) { return s_pa_on; }

void RADIO_Poll(void) {
  if (s_tx_active)
    return;

  BK4819_SelectReceiver(0);
  if (rx_required(0)) {
    s_rssi_raw[0] = BK4819_GetRSSI();
    s_noise_raw[0] = BK4819_GetNoise();
    s_glitch_raw[0] = BK4819_GetGlitch();
    s_sql_rx[0] = BK4819_IsSquelchOpen();
  } else {
    /* Repaid (REG_30=0) The chip doesn't make sense.. */
    s_rssi_raw[0] = 0;
    s_noise_raw[0] = 0;
    s_glitch_raw[0] = 0;
    s_sql_rx[0] = false;
  }
  if (s_hf_active) {
    /* RX1 into HF-transmitter (LO), their own RSSI/noise/glitch/noisy. */
    s_rssi_raw[1] = s_rssi_raw[0];
    s_noise_raw[1] = s_noise_raw[0];
    s_glitch_raw[1] = s_glitch_raw[0];
    s_sql_rx[1] = s_sql_rx[0];
  } else if (rx_required(1)) {
    BK4819_SelectReceiver(1);
    s_rssi_raw[1] = BK4819_GetRSSI();
    s_noise_raw[1] = BK4819_GetNoise();
    s_glitch_raw[1] = BK4819_GetGlitch();
    s_sql_rx[1] = BK4819_IsSquelchOpen();
  } else {
    s_rssi_raw[1] = 0;
    s_noise_raw[1] = 0;
    s_glitch_raw[1] = 0;
    s_sql_rx[1] = false;
  }
  if (s_rda_active) {
    uint16_t r = RDA5807_Rssi();
    if (r != 0xFFFFu) {
      s_rssi_raw[gActiveVfo] = (uint16_t)(r * 2u);
      s_noise_raw[gActiveVfo] = 0;
      s_glitch_raw[gActiveVfo] = 0;
    }
  }
  BK4819_SelectReceiver(gActiveVfo);
  /* Opening AF fresh-flag (k1-fw-logic). */
  squelch_update_af();
  bool sq_open = RADIO_SquelchOpen(gActiveVfo);
  RXLED_Set(sq_open);
  BL_OnSquelch(sq_open);
  RADIO_RefreshAudio();
}

/* --- Scanner.: single-track operation ----------------------- */

void RADIO_VfoAutoFilter(uint8_t vfo, uint32_t f10) {
  if (vfo > 1u)
    return;
  RADIO_VfoSetFilter(vfo, RADIO_ScanFilter(vfo, f10));
}

void RADIO_VfoTune(uint8_t vfo, uint32_t f10) {
  if (vfo > 1u)
    return;
  gVfo[vfo].f10 = f10;
  /* Foreground autofilter — here, most profoundly:
   * scanner/analyzer/The panorama is no longer considered by itself.. Recording. REG_33
   * inside RADIO_VfoSetFilter This only happens when the filter is changed.. */
  RADIO_VfoAutoFilter(vfo, f10);
  BK4819_SelectReceiver(vfo);
  /* BK4819 impulse VCO-calibration (REG_30) on every adjustment:
   * later SetFrequency without PLL remains on the old calibration and path
   * He's dead when he's gone. 0.2 MHz (tested 432→432.2: RSSI 95
   * instead 193, through 0.5 on). It was just here before. SetFrequency
   * speed — from-for RF-scan didn't see the signals. */
  BK4819_TuneTo(f10, false);
}

void RADIO_VfoSetAudio(uint8_t vfo, bool on) {
  if (vfo > 1u)
    return;
  gVfo[vfo].sql_open = on;
  if (on)
    audio_gate_open(vfo, BK4819_AF_FM);
  else
    audio_gate_close(vfo);
}

void RADIO_VfoSetFilter(uint8_t vfo, uint8_t filter) {
  if (vfo > 1u || filter >= RF_COUNT || gVfo[vfo].filter == filter)
    return;
  gVfo[vfo].filter = filter;
  /* REG_33 common (nutrition RXV and PIN-diodes): copy both,
   * And then we go back to the right path.. Don't touch the frequencies.. */
  apply_frontend();
  BK4819_SelectReceiver(vfo);
}

uint16_t RADIO_VfoRssi(uint8_t vfo) {
  if (vfo > 1u)
    return 0;
  BK4819_SelectReceiver(vfo);
  s_rssi_raw[vfo] = BK4819_GetRSSI();
  return s_rssi_raw[vfo];
}

void RADIO_VfoMeasure(uint8_t vfo, uint16_t *rssi, uint8_t *noise,
                      uint8_t *glitch) {
  if (vfo > 1u) {
    if (rssi)
      *rssi = 0;
    if (noise)
      *noise = 0;
    if (glitch)
      *glitch = 0;
    return;
  }
  BK4819_SelectReceiver(vfo);
  s_rssi_raw[vfo] = BK4819_GetRSSI();
  if (rssi)
    *rssi = s_rssi_raw[vfo];
  if (noise)
    *noise = BK4819_GetNoise();
  if (glitch)
    *glitch = BK4819_GetGlitch();
}

void RADIO_ScanPrepare(void) {
  /* The scanner needs two independent scanners. BK-path: RDA5807 hasim (n.?. if
   * remained on direct test from the console). */
  RDA5807_Sleep();
  s_rda_active = false;
  s_rda_band = false;
  /* From HF-regime RX1 could have stayed TX (heterodyne). The scanner needs two.
   * independent receiver, That is why we are forced to return RX1 into RX. */
  if (s_hf_active) {
    BK4819_SelectReceiver(1);
    BK4819_WriteRegister(BK4819_REG_36, 0x0000);
    BK4819_RX_TurnOn();
    s_hf_active = false;
  }
  for (uint8_t i = 0; i < 2u; i++) {
    BK4819_SelectReceiver(i);
    /* Active. BK may have been repaid in FM-broadcasting — return RX. */
    if (s_bk_off[i]) {
      BK4819_RX_TurnOn();
      s_bk_off[i] = false;
    }
    BK4819_SetModulation(MOD_FM);
    BK4819_SetFilterBandwidth(BK4819_FILTER_BW_7k);
    BK4819_SetAGC(true, AUTO_GAIN_INDEX);
    audio_gate_close(i);
  }
  BK4819_SelectReceiver(0);
  /* Both tracts are awake. — Now the frontend can be fully included.. */
  apply_frontend();
  RADIO_RefreshAudio();
}

void RADIO_ApplyBand(uint32_t f10, uint8_t step_idx) {
  if (f10 > F10_MAX)
    return;
  int8_t b = band_for_freq(f10);
  Vfo *v = &gVfo[gActiveVfo];
  v->f10 = f10;
  v->step = step_idx < STEP_COUNT ? step_idx : BANDS[b >= 0 ? b : 0].step;
  v->mod = b >= 0 ? BANDS[b].mod : RADIO_MOD_FM;
  v->bw = b >= 0 ? BANDS[b].bw : BK4819_FILTER_BW_12k;
  v->sql_open = true;
  radio_apply();
}

uint8_t RADIO_ScanFilter(uint8_t vfo, uint32_t f10) {
  /* Autofilter by frequency for each path.
   * RX0 can only 150/430, though F430 (wide low-pass filter) on this board
   * win F150 nearly everywhere: F150 varicapian
   * fails 145 cut 18..118. Therefore RX0 — always F430
   * (for HF <18 MHz bit REG_33 anyway apply_hf()). */
  if (vfo == 0u)
    return RF_430;

  /* RX1 (BK4819N) — complete. Boundaries removed by generator tinySA
   * (FM, -75 dBm doorway, RSSI later VCO-calibration): 600 best
   * keeper 32..255, 50 — 255..590, 600 — 590..760, 800 — 760..900,
   * 50 — 900..1150, 800 — 1150..1300. */
  if (f10 < 1800u * KHZ)
    return RF_SW_MW;
  if (f10 < 32u * MHZ)
    return RF_30;
  if (f10 < 255u * MHZ)
    return RF_600;
  if (f10 < 590u * MHZ)
    return RF_50;
  if (f10 < 760u * MHZ)
    return RF_600;
  if (f10 < 900u * MHZ)
    return RF_800;
  if (f10 < 1150u * MHZ)
    return RF_50;
  return RF_800;
}

uint16_t RADIO_RssiRawAt(uint8_t i) { return i <= 1u ? s_rssi_raw[i] : 0; }

uint8_t RADIO_NoiseAt(uint8_t i) { return i <= 1u ? s_noise_raw[i] : 0; }

uint8_t RADIO_GlitchAt(uint8_t i) { return i <= 1u ? s_glitch_raw[i] : 0; }

int16_t RADIO_RssiDbmAt(uint8_t i) { return Rssi2DBm(s_rssi_raw[i]); }

uint32_t RADIO_Freq(void) { return gVfo[gActiveVfo].f10; }

uint32_t RADIO_StepF10(void) {
  return STEP_F10[gVfo[gActiveVfo].step];
}

uint32_t RADIO_StepF10At(uint8_t step) {
  return step < STEP_COUNT ? STEP_F10[step] : 0;
}

uint8_t RADIO_StepCount(void) { return STEP_COUNT; }

const char *RADIO_BandName(void) {
  int8_t b = band_for_freq(gVfo[gActiveVfo].f10);
  return b < 0 ? "---" : BANDS[b].name;
}



const char *RADIO_ModName(uint8_t mod) {
  return mod < RADIO_MOD_COUNT ? MOD_NAMES[mod] : "?";
}

const char *RADIO_BandwidthName(uint8_t bw) {
  return bw < 10u ? BW_NAMES[bw] : "?";
}

const char *RADIO_StepName(uint8_t step) {
  return step < STEP_COUNT ? STEP_NAMES[step] : "?";
}

const char *RADIO_FilterName(uint8_t filter) {
  return filter < RF_COUNT ? FILTER_NAMES[filter] : "?";
}

bool RADIO_SquelchOpen(uint8_t i) {
  return i <= 1u ? (s_monitor[i] || s_sql_rx[i]) : false;
}

bool RADIO_IsRda(void) { return s_rda_active; }

bool RADIO_HfActive(void) { return s_hf_active; }
