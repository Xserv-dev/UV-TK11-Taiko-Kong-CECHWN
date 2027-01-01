#include "panorama.h"

#include "../driver/bk4819.h"
#include "../ui/graphics.h"
#include "delay.h"
#include "misc.h"
#include "radio.h"
#include "save.h"

/* Central point in the array (zeroshift). 64 point -> 2 px point-on
 * screenwidth 128. */
#define PANORAMA_CENTER (PANORAMA_POINTS / 2u)
/* Customization boundary BK4819 (how F10_MAX into radio.c). */
#define PANORAMA_F10_MAX (1300u * MHZ)

/* Pause after restructuring before reading RSSI; inside TuneTo already 300 us
 * on VCO. We do., if RSSI-The register has been updated at a new frequency.. */
#define PANORAMA_SETTLE_US 3000u

static bool s_on;
static bool s_arrow;
static uint8_t s_inactive;
static Vfo s_saved;
static uint16_t s_pts[PANORAMA_POINTS];
static uint8_t s_idx;
static uint8_t s_cursor;
static uint32_t s_center;
static uint32_t s_step;

bool PANORAMA_Active(void) { return s_on; }
bool PANORAMA_ArrowMode(void) { return s_arrow; }
uint8_t PANORAMA_Cursor(void) { return s_cursor; }

/* Dot frequency i current-window; maybe < 0 bottom. */
static int64_t point_freq_i(uint8_t i) {
  return (int64_t)s_center +
         ((int64_t)i - (int64_t)PANORAMA_CENTER) * (int64_t)s_step;
}

static void clear_points(void) {
  for (uint8_t i = 0; i < PANORAMA_POINTS; i++)
    s_pts[i] = 0;
}

bool PANORAMA_Start(void) {
  if (s_on)
    return true;
  /* In HF-mode RX1 heterodyne TX — They can't scan.. */
  if (RADIO_HfActive())
    return false;

  s_inactive = (uint8_t)(1u - gActiveVfo);
  s_saved = gVfo[s_inactive];
  s_center = gVfo[gActiveVfo].f10;
  s_step = RADIO_StepF10();
  if (s_step == 0u)
    s_step = 1250u; /* 12.5 kHz */
  s_arrow = false;
  s_cursor = PANORAMA_CENTER;
  s_idx = 0;
  clear_points();

  /* While the review is on, inactive VFO each RADIO_Apply() remains
   * FM/12k soundless (Otherwise, changing the settings of the active path will return it.
   * preserved modulation/strip and ruin the measurement). Filter — centrally. */
  gVfo[s_inactive].f10 = s_center;
  gVfo[s_inactive].mod = RADIO_MOD_FM;
  gVfo[s_inactive].bw = BK4819_FILTER_BW_12k;
  gVfo[s_inactive].sql_open = false;
  /* When off multiwatch dormant. */
  RADIO_ForceReceiver(s_inactive, true);
  RADIO_Apply();
  /* AF DAC scanner: AF mute (REG_47) remains,
   * full reset REG_30 At each point, it re-includes DAC his
   * Transitional processes are heard in the common audio point as buzzing. */
  BK4819_SelectReceiver(s_inactive);
  BK4819_ToggleAFDAC(false);
  BK4819_SelectReceiver(gActiveVfo);

  s_on = true;
  UI_RequestRedraw();
  return true;
}

void PANORAMA_Stop(void) {
  if (!s_on)
    return;
  s_on = false;
  s_arrow = false;
  /* Return the inactive tract to that state, before the panorama. */
  gVfo[s_inactive] = s_saved;
  RADIO_ForceReceiver(s_inactive, false);
  RADIO_Apply();
  /* AF DAC shut off — return, otherwise
   * inactive VFO sound out. If the tract is now redundant (multiwatch
   * off and no monitor.), REG_30 No touching — It'll turn it on again.. */
  if (RADIO_ReceiverOn(s_inactive)) {
    BK4819_SelectReceiver(s_inactive);
    BK4819_ToggleAFDAC(true);
    BK4819_SelectReceiver(gActiveVfo);
  }
  UI_RequestRedraw();
}

/* Exact viewpoint: frequency, Then we drop the tract completely.
 * (REG_30 = 0) turn on RX again (0xBFF1 on VCO-calibration, without AF
 * DAC — No need for the sound of this track). So. RSSI/AGC tailless
 * preceding frequency, A general audio point does not hear the restart DAC. */
#define PANORAMA_RX_ON (0xBFF1u & ~BK4819_REG_30_ENABLE_AF_DAC)

static void panorama_tune(uint8_t vfo, uint32_t f10) {
  gVfo[vfo].f10 = f10;
  RADIO_VfoAutoFilter(vfo, f10);
  BK4819_SelectReceiver(vfo);
  BK4819_SetFrequency(f10);
  BK4819_WriteRegister(BK4819_REG_30, 0x0000);
  __udelay(300);
  BK4819_WriteRegister(BK4819_REG_30, PANORAMA_RX_ON);
}

/* Refocus the review on frequency center: zero out
 * expose RF-Inactive tract filter under new frequency. */
static void panorama_recenter(uint32_t center, uint32_t step) {
  s_center = center;
  s_step = step;
  s_cursor = PANORAMA_CENTER;
  s_idx = 0;
  clear_points();
}

void PANORAMA_ToggleArrow(void) {
  if (!s_on)
    return;
  uint32_t step = RADIO_StepF10();
  if (step == 0u)
    step = 1250u;
  /* Both sides focus on the current frequency of active VFO:
   * when entering arrow mode, it coincides with the center, exiting — one
   * point, where the arrow went. */
  s_arrow = !s_arrow;
  panorama_recenter(gVfo[gActiveVfo].f10, step);
  UI_RequestRedraw();
}

bool PANORAMA_MoveArrow(int8_t dir) {
  if (!s_on || !s_arrow)
    return false;

  int16_t c = (int16_t)s_cursor + (dir > 0 ? 1 : -1);
  if (c < 0)
    c = 0;
  if (c >= (int16_t)PANORAMA_POINTS)
    c = (int16_t)PANORAMA_POINTS - 1;
  if ((uint8_t)c == s_cursor)
    return true;

  int64_t f = point_freq_i((uint8_t)c);
  if (f < 0 || f > (int64_t)PANORAMA_F10_MAX)
    return true;

  s_cursor = (uint8_t)c;
  /* Arrow step — stride VFO: move one point of the window. */
  gVfo[gActiveVfo].f10 = (uint32_t)f;
  RADIO_Apply();
  SAVE_MarkDirty();
  UI_RequestRedraw();
  return true;
}

void PANORAMA_Update(void) {
  if (!s_on)
    return;

  /* Active. VFO gone HF — RX1 heterodyne, review impossible. */
  if (RADIO_HfActive()) {
    PANORAMA_Stop();
    return;
  }

  uint32_t center = gVfo[gActiveVfo].f10;
  uint32_t step = RADIO_StepF10();
  if (step == 0u)
    step = 1250u;

  bool reset = (step != s_step);
  if (s_arrow) {
    /* Spectrum stands: reset only if the active frequency is not removed by arrow
     * (frequency input) shift. */
    int64_t want = point_freq_i(s_cursor);
    if (want < 0 || want > (int64_t)PANORAMA_F10_MAX ||
        (uint32_t)want != center)
      reset = true;
  } else {
    /* Regular regime: spectrum follows active VFO. */
    if (center != s_center)
      reset = true;
  }
  if (reset)
    panorama_recenter(center, step);

  int64_t f = point_freq_i(s_idx);
  uint16_t rssi = 0;
  if (f >= 0 && f <= (int64_t)PANORAMA_F10_MAX) {
    panorama_tune(s_inactive, (uint32_t)f);
    __udelay(PANORAMA_SETTLE_US);
    RADIO_VfoMeasure(s_inactive, &rssi, NULL, NULL);
  }
  s_pts[s_idx] = rssi;

  if (++s_idx >= PANORAMA_POINTS) {
    s_idx = 0;
    UI_RequestRedraw();
  }
}

uint16_t PANORAMA_Point(uint8_t i) {
  return i < PANORAMA_POINTS ? s_pts[i] : 0;
}

uint32_t PANORAMA_HalfSpan(void) { return s_on ? PANORAMA_CENTER * s_step : 0; }
