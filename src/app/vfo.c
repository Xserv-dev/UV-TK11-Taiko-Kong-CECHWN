#include "vfo.h"

#include "../driver/st7565.h"
#include "../driver/systick.h"
#include "../driver/battery.h"
#include "../helper/measurements.h"
#include "../misc.h"
#include "../ui/graphics.h"
#include "analyser.h"
#include "fc.h"
#include "hfscan.h"
#include "loot.h"
#include "panorama.h"
#include "radio.h"
#include "scan.h"
#include "settings.h"
#include "torch.h"
#include "vfomenu.h"

/* Frequency input in style rt860-fw (NumVal from rt880): figure — megahertz,
 * the point is placed automatically when the whole part is overflowed or manually
 * keyboard `*`. */
#define EDIT_MAX_INT 1300u
#define EDIT_MAX_FRAC 5u
#define MSG_MS 1500u

static const uint32_t POW10[] = {1, 10, 100, 1000, 10000, 100000};

static bool s_edit;
static uint8_t s_ptt_pressed_mask;
static bool s_side2_pending;
static bool s_band_hold;
static bool s_function_mode;
/* Long time. MENU opens; Letting go doesn’t have to do anything anymore.. */
static bool s_menu_swallow;
static char s_buf[12];
static uint8_t s_len;
static uint8_t s_frac;
static bool s_dot;

static char s_msg[12];
static uint32_t s_msg_until;

static void set_msg(const char *m) {
  uint8_t i = 0;
  while (m[i] && i < sizeof(s_msg) - 1u) {
    s_msg[i] = m[i];
    i++;
  }
  s_msg[i] = 0;
  s_msg_until = systick_ms() + MSG_MS;
}

static bool msg_active(void) {
  return s_msg[0] && (int32_t)(s_msg_until - systick_ms()) > 0;
}

static void edit_start(void) {
  s_edit = true;
  s_len = 0;
  s_frac = 0;
  s_dot = false;
  s_buf[0] = 0;
}

static void edit_abort(void) {
  s_edit = false;
  s_len = 0;
  s_frac = 0;
  s_dot = false;
  s_buf[0] = 0;
}

static uint32_t edit_int_part(void) {
  uint32_t v = 0;
  for (uint8_t i = 0; i < s_len; i++) {
    if (s_buf[i] == '.')
      break;
    v = v * 10u + (uint32_t)(s_buf[i] - '0');
  }
  return v;
}

static void edit_add(uint8_t digit) {
  if (s_len >= sizeof(s_buf) - 2u)
    return;
  if (s_dot && s_frac >= EDIT_MAX_FRAC)
    return;

  if (!s_dot && s_len > 0u) {
    uint32_t new_int = edit_int_part() * 10u + digit;
    if (new_int > EDIT_MAX_INT) {
      s_buf[s_len++] = '.';
      s_buf[s_len] = 0;
      s_dot = true;
      s_frac = 0;
    }
  }
  if (s_len >= sizeof(s_buf) - 2u)
    return;

  s_buf[s_len++] = (char)('0' + digit);
  s_buf[s_len] = 0;
  if (s_dot)
    s_frac++;
}

static void edit_dot(void) {
  if (s_dot || s_len == 0u || s_len >= sizeof(s_buf) - 2u)
    return;
  s_buf[s_len++] = '.';
  s_buf[s_len] = 0;
  s_dot = true;
  s_frac = 0;
}

static void edit_backspace(void) {
  if (!s_len) {
    edit_abort();
    return;
  }
  s_len--;
  if (s_buf[s_len] == '.') {
    s_dot = false;
    s_frac = 0;
  } else if (s_dot && s_frac > 0u) {
    s_frac--;
  }
  s_buf[s_len] = 0;
  if (!s_len)
    edit_abort();
}

static uint32_t edit_value(void) {
  uint32_t int_part = 0;
  uint32_t frac = 0;
  uint8_t fd = 0;
  bool dot = false;

  for (uint8_t i = 0; i < s_len; i++) {
    char c = s_buf[i];
    if (c == '.') {
      dot = true;
    } else if (c >= '0' && c <= '9') {
      if (dot) {
        frac = frac * 10u + (uint32_t)(c - '0');
        fd++;
      } else {
        int_part = int_part * 10u + (uint32_t)(c - '0');
      }
    }
  }
  uint32_t v = int_part * MHZ;
  if (fd) {
    if (fd > EDIT_MAX_FRAC)
      fd = EDIT_MAX_FRAC;
    v += frac * POW10[EDIT_MAX_FRAC - fd];
  }
  return v;
}

static void edit_confirm(void) {
  if (!s_edit)
    return;
  if (!s_len) {
    edit_abort();
    return;
  }

  uint32_t f = edit_value();
  if (f > EDIT_MAX_INT * MHZ) {
    set_msg("RANGE");
    return;
  }
  if (RADIO_TuneTo(f)) {
    edit_abort();
    set_msg("TUNED");
  } else {
    set_msg("RANGE");
  }
}

static void handle_edit_key(KEY_Code_t key, KEY_State_t event) {
  if (event == KEY_EVENT_PRESS) {
    if (key >= KEY_0 && key <= KEY_9) {
      edit_add((uint8_t)(key - KEY_0));
      return;
    }
  }
  if (event != KEY_EVENT_RELEASE)
    return;

  switch (key) {
  case KEY_STAR:
    edit_dot();
    break;
  case KEY_HASH:
    edit_backspace();
    break;
  case KEY_MENU:
  case KEY_PTT:
  case KEY_PTT2:
    edit_confirm();
    break;
  case KEY_EXIT:
    edit_backspace();
    break;
  default:
    break;
  }
}

void VFO_HandleKey(KEY_Code_t key, KEY_State_t event) {
  /* Modal menu: openly — All the input goes to them.. Release MENU,
   * opened up (long-press), swallow. */
  if (event == KEY_EVENT_RELEASE && key == KEY_MENU && s_menu_swallow) {
    s_menu_swallow = false;
    return;
  }
  if (SETTINGS_Active()) {
    SETTINGS_HandleKey(key, event);
    return;
  }
  if (VFOMENU_Active()) {
    VFOMENU_HandleKey(key, event);
    return;
  }

  if (!s_edit && (key == KEY_PTT || key == KEY_PTT2)) {
    uint8_t key_mask = key == KEY_PTT ? 1u : 2u;
    if (event == KEY_EVENT_PRESS) {
      s_ptt_pressed_mask |= key_mask;
      if (!RADIO_TxActive()) {
        if (RADIO_TxFrequencyAllowed(gVfo[gActiveVfo].f10) &&
            gVfo[gActiveVfo].mod == RADIO_MOD_FM && PANORAMA_Active())
          PANORAMA_Stop();
        if (RADIO_TxStart())
          set_msg("TX");
        else {
          s_ptt_pressed_mask = 0;
          set_msg(RADIO_TxFrequencyAllowed(gVfo[gActiveVfo].f10)
                      ? "FM ONLY"
                      : "TX LOCK");
        }
      }
      return;
    }
    if (event == KEY_EVENT_RELEASE) {
      s_ptt_pressed_mask &= (uint8_t)~key_mask;
      if (!s_ptt_pressed_mask && RADIO_TxActive()) {
        RADIO_TxStop();
        set_msg("RX");
      }
      return;
    }
  }
  if (RADIO_TxActive())
    return;

  /* Panorama: EXIT (extrafrequency) long BAND — exit. */
  if (!s_edit && PANORAMA_Active() && event == KEY_EVENT_RELEASE &&
      key == KEY_EXIT) {
    PANORAMA_Stop();
    return;
  }
  if (event == KEY_EVENT_HOLD && key == KEY_BAND) {
    if (s_edit)
      edit_abort();
    s_band_hold = true;
    if (PANORAMA_Active())
      PANORAMA_Stop();
    else if (!PANORAMA_Start())
      set_msg("HF NO SPEC");
    return;
  }

  /* Long. 4 — frequency FC double-receiver. */
  if (event == KEY_EVENT_HOLD && key == KEY_4) {
    if (s_edit)
      edit_abort();
    PANORAMA_Stop();
    FC_Start();
    return;
  }

  /* Long. 5 — multi-band scanner for selected ranges. */
  if (event == KEY_EVENT_HOLD && key == KEY_5) {
    if (s_edit)
      edit_abort();
    PANORAMA_Stop();
    SCAN_Start();
    return;
  }

  /* Long. 0 — scanner HF-broadcasting (120n..16n) upconverter. */
  if (event == KEY_EVENT_HOLD && key == KEY_0) {
    if (s_edit)
      edit_abort();
    PANORAMA_Stop();
    if (!HFSCAN_Start())
      set_msg("HF FAIL");
    return;
  }

  /* Long. SIDE2 — flashlight; short-press (leave) — noisemaker RX1. */
  if (event == KEY_EVENT_HOLD && key == KEY_SIDE2) {
    s_side2_pending = false;
    set_msg(TORCH_Toggle() ? "TORCH ON" : "TORCH OFF");
    return;
  }

  if (s_edit) {
    handle_edit_key(key, event);
    return;
  }

  if (event == KEY_EVENT_RELEASE && key == KEY_HASH) {
    s_function_mode = !s_function_mode;
    UI_RequestRedraw();
    return;
  }
  if (s_function_mode) {
    if (key == KEY_5) {
      if (event == KEY_EVENT_RELEASE) {
        s_function_mode = false;
        PANORAMA_Stop();
        if (!ANALYSER_Start())
          set_msg("HF NO SPEC");
      }
      return;
    }
    if (event == KEY_EVENT_PRESS)
      s_function_mode = false;
  }

  /* Long. * — spectrograph (short-open loot). */
  if (event == KEY_EVENT_HOLD && key == KEY_STAR) {
    PANORAMA_Stop();
    if (!ANALYSER_Start())
      set_msg("HF NO SPEC");
    return;
  }

  /* The number immediately opens the input. (like rt860). */
  if (event == KEY_EVENT_PRESS && key >= KEY_0 && key <= KEY_9) {
    edit_start();
    edit_add((uint8_t)(key - KEY_0));
    return;
  }

  if (event == KEY_EVENT_PRESS && key == KEY_SIDE1) {
    RADIO_ToggleSquelch(0);
    return;
  }
  /* SIDE2: short — noisemaker RX1, lengthy — lighting (centimeter. higher), therefore
     We switch the noise only on the release., if there was no long press. */
  if (event == KEY_EVENT_PRESS && key == KEY_SIDE2) {
    s_side2_pending = true;
    return;
  }
  if (event == KEY_EVENT_RELEASE && key == KEY_SIDE2) {
    if (s_side2_pending) {
      s_side2_pending = false;
      RADIO_ToggleSquelch(1);
    }
    return;
  }

  if (event == KEY_EVENT_PRESS || event == KEY_EVENT_HOLD ||
      event == KEY_EVENT_REPEAT) {
    /* Long time. MENU — menu (Settings), long MENU into k1-fw.
     * Short. MENU (below, leave) — radio VFO. */
    if (event == KEY_EVENT_HOLD && key == KEY_MENU) {
      VFOMENU_Close();
      PANORAMA_Stop();
      s_band_hold = false;
      s_side2_pending = false;
      SETTINGS_Open();
      s_menu_swallow = true;
      UI_RequestRedraw();
      return;
    }
    if (key == KEY_RIGHT) {
      if (PANORAMA_Active() && PANORAMA_ArrowMode())
        PANORAMA_MoveArrow(+1);
      else {
        RADIO_NextStep(+1);
      }
    } else if (key == KEY_LEFT) {
      if (PANORAMA_Active() && PANORAMA_ArrowMode())
        PANORAMA_MoveArrow(-1);
      else {
        RADIO_NextStep(-1);
      }
    } else if (event == KEY_EVENT_HOLD && key == KEY_AB)
      RADIO_NextBandwidth(); /* long A/B — strip IF */
    else if (event == KEY_EVENT_HOLD && key == KEY_VM) {
      RADIO_ToggleRssiUpdates();
      set_msg(RADIO_RssiUpdatesEnabled() ? "RSSI ON" : "RSSI OFF");
    }
    return;
  }

  if (event != KEY_EVENT_RELEASE)
    return;

  switch (key) {
  case KEY_BAND:
    if (s_band_hold) {
      s_band_hold = false;
      break;
    }
    if (PANORAMA_Active()) {
      PANORAMA_ToggleArrow(); /* short BAND panorama — shooter/spectrum */
      break;
    }
    PANORAMA_Stop();
    SCAN_OpenSelector(); /* short BAND — range-list */
    break;
  case KEY_MENU:
    SETTINGS_Close();
    PANORAMA_Stop();
    s_band_hold = false;
    s_side2_pending = false;
    VFOMENU_Open();
    break;
  case KEY_AB:
    PANORAMA_Stop();
    RADIO_NextReceiver(); /* short A/B — receiver/VFO */
    break;
  case KEY_VM:
    RADIO_NextStepSize();
    break;
  case KEY_STAR:
    PANORAMA_Stop();
    LOOT_Open();
    break;
  default:
    break;
  }
}

/* The stripe RSSI (species k1-fw UI_RSSIBar: leveling, division
 * 10 dB major 50, dBm right). Compact — 6 px, two bars
 * double-block VFO. */
static void draw_rssi_bar(uint8_t vfo, uint8_t y) {
  uint16_t rssi = RADIO_RssiRawAt(vfo);
  if (rssi == 0)
    return;

  const uint8_t H = 6;
  const uint8_t BAR_WIDTH = LCD_WIDTH - 22;
  const uint8_t BAR_BASE = y + H - 1;

  FillRect(0, y, LCD_WIDTH, H, C_CLEAR);

  uint8_t rssi_w =
      (uint8_t)ConvertDomain(rssi, RSSI_MIN, RSSI_MAX, 0, BAR_WIDTH);

  FillRect(0, y + 1, rssi_w, 3, C_FILL);
  DrawHLine(0, y + 4, BAR_WIDTH, C_FILL);

  const int16_t dbm_min = Rssi2DBm(RSSI_MIN);
  const int16_t dbm_max = Rssi2DBm(RSSI_MAX);
  for (int16_t r = dbm_min; r < dbm_max; r++) {
    if (r % 10 == 0) {
      FillRect((uint8_t)ConvertDomain(r, dbm_min, dbm_max, 0, BAR_WIDTH),
               (uint8_t)(y + 4 - (r % 50 == 0 ? 2 : 1)), 1,
               r % 50 == 0 ? 2 : 1, C_INVERT);
    }
  }

  PrintSmallEx(LCD_WIDTH - 1, BAR_BASE, POS_R, C_FILL, "%d",
               RADIO_RssiDbmAt(vfo));
}

/* Draw one VFO row: active VFO label, large frequency, modulation, tuning
 * step, bandwidth, squelch level, and an RSSI bar when squelch is open. */
static void draw_vfo_block(uint8_t i, uint8_t top) {
  Vfo *v = &gVfo[i];
  bool act = (i == gActiveVfo);

  uint32_t f = v->f10;
  uint16_t fp1 = f / MHZ;
  uint16_t fp2 = f / 100 % 1000;
  uint8_t fp3 = f % 100;

  uint8_t freq_y = (uint8_t)(top + 14);

  /* Keep the small hundredths digits clear of the large frequency. */
  uint16_t w_tens = TextWidthMedium("%02u", fp3);
  uint8_t freq_x = (uint8_t)(LCD_WIDTH - 2u - w_tens);

  if (act)
    FillRect(0, top, 27, 9, C_FILL);
  PrintMediumEx(1, (uint8_t)(top + 7), POS_L, act ? C_INVERT : C_FILL,
                "VFO %c", i ? 'B' : 'A');

  if (s_edit && act) {
    PrintBiggestDigitsEx(freq_x, freq_y, POS_R, C_FILL, "%s",
                         s_len ? s_buf : "0");
  } else {
    PrintBiggestDigitsEx(freq_x, freq_y, POS_R, C_FILL, "%4u.%03u", fp1, fp2);
    PrintMediumEx(LCD_WIDTH - 1, freq_y, POS_R, C_FILL, "%02u", fp3);
  }

  PrintSmallEx(0, (uint8_t)(top + 21), POS_L, C_FILL, "%s",
               RADIO_ModName(v->mod));
  PrintSmallEx(LCD_WIDTH - 1, (uint8_t)(top + 21), POS_R, C_FILL,
               "%s %s SQL%u", RADIO_StepName(v->step),
               RADIO_BandwidthName(v->bw), v->sql_value);

  if (RADIO_SquelchOpen(i) &&
      (act || (RADIO_MultiwatchOn() && !RADIO_HfActive())))
    draw_rssi_bar(i, (uint8_t)(top + 16));
}

/* Top of the blocks: A at 7..28, B at 39..60. */
#define VFO_A_TOP 7u
#define VFO_B_TOP 39u

/* Panorama: 64 point of inactive tract around active frequency VFO.
 * Active. VFO continues, frequency — centre (shooter). */
#define PAN_GRAPH_TOP 34
#define PAN_GRAPH_BASE 57
/* Minimum scale 20 dB; 2 unit raw RSSI = 1 dB. */
#define PAN_GRAPH_MIN_SPAN 40u

static void draw_panorama(void) {
  UI_ClearStatus();
  UI_ClearScreen();

  Vfo *a = &gVfo[gActiveVfo];
  uint32_t half = PANORAMA_HalfSpan();

  PrintSmallEx(0, 6, POS_L, C_FILL, "%s %c",
               PANORAMA_ArrowMode() ? "ARROW" : "SPEC",
               gActiveVfo ? 'B' : 'A');
  if (half >= MHZ)
    PrintSmallEx(LCD_WIDTH - 1, 6, POS_R, C_FILL, "+/-%u.%01uM", half / MHZ,
                 (half % MHZ) / (MHZ / 10u));
  else
    PrintSmallEx(LCD_WIDTH - 1, 6, POS_R, C_FILL, "+/-%uk", half / KHZ);
  DrawHLine(0, 8, LCD_WIDTH, C_FILL);

  if (s_edit)
    PrintBiggestDigitsEx(LCD_WIDTH - 1, 22, POS_R, C_FILL, "%s",
                         s_len ? s_buf : "0");
  else
    PrintBiggestDigitsEx(LCD_WIDTH - 1, 22, POS_R, C_FILL, "%u.%05u",
                         a->f10 / MHZ, a->f10 % MHZ);
  PrintMediumEx(0, 22, POS_L, C_FILL, ">%c", gActiveVfo ? 'B' : 'A');
  PrintSmallEx(0, 28, POS_L, C_FILL, "%s %s %ddBm",
               RADIO_FilterName(a->filter), RADIO_ModName(a->mod),
               RADIO_RssiDbmAt(gActiveVfo));

  DrawRect(0, PAN_GRAPH_TOP, LCD_WIDTH, PAN_GRAPH_BASE - PAN_GRAPH_TOP + 1,
           C_FILL);

  const uint8_t inner_h = (uint8_t)(PAN_GRAPH_BASE - PAN_GRAPH_TOP - 1);
  /* Lower border — noise-shelf (passage), upper — peak, but
   * not 20 dB. zeroes — not yet measured/pointless. */
  uint16_t lo = 0xFFFFu;
  uint16_t hi = 0;
  for (uint8_t i = 0; i < PANORAMA_POINTS; i++) {
    uint16_t r = PANORAMA_Point(i);
    if (!r)
      continue;
    if (r < lo)
      lo = r;
    if (r > hi)
      hi = r;
  }
  if (lo > hi) {
    lo = RSSI_MIN;
    hi = RSSI_MAX;
  } else if (hi < lo + PAN_GRAPH_MIN_SPAN) {
    hi = (uint16_t)(lo + PAN_GRAPH_MIN_SPAN);
  }

  for (uint8_t i = 0; i < PANORAMA_POINTS; i++) {
    uint8_t h =
        (uint8_t)ConvertDomain(PANORAMA_Point(i), lo, hi, 0, inner_h);
    if (h)
      FillRect((int16_t)(i * 2u), (int16_t)(PAN_GRAPH_BASE - h), 2, h,
               C_FILL);
  }

  /* Shooter: window (race-spectrum) point (shooter). */
  int16_t ax = (int16_t)((uint16_t)PANORAMA_Cursor() * 2u);
  FillRect((int16_t)(ax - 3), PAN_GRAPH_TOP - 5, 7, 1, C_FILL);
  FillRect((int16_t)(ax - 2), PAN_GRAPH_TOP - 4, 5, 1, C_FILL);
  FillRect((int16_t)(ax - 1), PAN_GRAPH_TOP - 3, 3, 1, C_FILL);
  PutPixel((uint8_t)ax, (uint8_t)(PAN_GRAPH_TOP - 2), C_FILL);

  if (s_edit) {
    PrintSmallEx(0, 62, POS_L, C_FILL, "ENTRY MHz *=. #=DEL");
    PrintSmallEx(LCD_WIDTH - 1, 62, POS_R, C_FILL, "MENU=OK");
  } else if (msg_active()) {
    PrintSmallEx(0, 62, POS_L, C_FILL, "%s", s_msg);
    PrintSmallEx(LCD_WIDTH - 1, 62, POS_R, C_FILL, "EXIT=stop");
  } else {
    PrintSmallEx(0, 62, POS_L, C_FILL, "EXIT=stop");
  }
}

static void draw_status_battery_percent(void) {
  PrintSmallEx(LCD_WIDTH - 1, 4, POS_R, C_FILL, "%u%%", gBatteryPercent);
}

void VFO_Render(void) {
  /* The main menu covers the entire screen. */
  if (SETTINGS_Active()) {
    SETTINGS_Render();
    ST7565_Blit();
    return;
  }

  if (PANORAMA_Active()) {
    draw_panorama();
    if (VFOMENU_Active())
      VFOMENU_Render();
    ST7565_Blit();
    return;
  }

  UI_ClearStatus();
  UI_ClearScreen();

  /* Status bar and two stacked VFO rows. */
  DrawHLine(0, 6, LCD_WIDTH, C_FILL);
  draw_status_battery_percent();
  if (s_function_mode)
    PrintSmallEx(0, 4, POS_L, C_FILL, "F");
  if (RADIO_TxActive())
    PrintSmallEx(1, 4, POS_L, C_FILL, "TX");
  draw_vfo_block(0, VFO_A_TOP);
  const uint8_t divider_y = (uint8_t)(LCD_HEIGHT / 2u + 3u);
  DrawHLine(0, divider_y, LCD_WIDTH, C_CLEAR);
  for (uint8_t x = 0; x < LCD_WIDTH; x += 4u)
    PutPixel(x, divider_y, C_FILL);
  draw_vfo_block(1, VFO_B_TOP);

  /* The radio menu is drawn over the left side of the screen. VFO. */
  if (VFOMENU_Active())
    VFOMENU_Render();

  ST7565_Blit();
}
