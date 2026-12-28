#include "vfomenu.h"

#include "../driver/bk4819.h"
#include "../external/printf/printf.h"
#include "../helper/menu.h"
#include "../ui/fonts/f4hwn/f4hwn_font.h"
#include "misc.h"
#include "radio.h"
#include "settings.h"
#include "css_codes.h"

/* Radio parameters for the selected receiver, rendered with the shared
 * CECHWN-style full-screen menu. */

enum {
  VFO_CSS_RX_DCS,
  VFO_CSS_RX_CTCSS,
  VFO_CSS_TX_DCS,
  VFO_CSS_TX_CTCSS,
};

static bool s_active;

static void get_receiver(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  snprintf(buf, n, "%c", gActiveVfo ? 'B' : 'A');
}

static void change_receiver(const MenuItem *item, bool up) {
  (void)item;
  (void)up;
  RADIO_NextReceiver();
}

static void get_mod(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  snprintf(buf, n, "%s", RADIO_ModName(gVfo[gActiveVfo].mod));
}

static void change_mod(const MenuItem *item, bool up) {
  (void)item;
  uint8_t m = gVfo[gActiveVfo].mod;
  m = up ? (uint8_t)((m + 1u) % RADIO_MOD_COUNT)
         : (uint8_t)((m + RADIO_MOD_COUNT - 1u) % RADIO_MOD_COUNT);
  RADIO_SetMod(m);
}

static void get_bw(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  snprintf(buf, n, "%s", RADIO_BandwidthName(gVfo[gActiveVfo].bw));
}

static void change_bw(const MenuItem *item, bool up) {
  (void)item;
  uint8_t bw = gVfo[gActiveVfo].bw;
  bw = up ? (uint8_t)((bw + 1u) % 10u) : (uint8_t)((bw + 9u) % 10u);
  RADIO_SetBandwidth(bw);
}

static void get_wn(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  snprintf(buf, n, "%s",
           gVfo[gActiveVfo].bw >= BK4819_FILTER_BW_12k ? "Wide" : "Narrow");
}

static void change_wn(const MenuItem *item, bool up) {
  (void)item;
  (void)up;
  uint8_t bw = gVfo[gActiveVfo].bw;
  RADIO_SetBandwidth(bw >= BK4819_FILTER_BW_12k
                         ? BK4819_FILTER_BW_7k
                         : BK4819_FILTER_BW_12k);
}

static void get_step(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  snprintf(buf, n, "%s", RADIO_StepName(gVfo[gActiveVfo].step));
}

static void change_step(const MenuItem *item, bool up) {
  (void)item;
  uint8_t count = RADIO_StepCount();
  uint8_t st = gVfo[gActiveVfo].step;
  st = up ? (uint8_t)((st + 1u) % count)
          : (uint8_t)((st + count - 1u) % count);
  RADIO_SetStep(st);
}

static void get_gain(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  (void)n;
  bkAttToS(buf, RADIO_GainIndex());
}

static void change_gain(const MenuItem *item, bool up) {
  (void)item;
  uint8_t g = RADIO_GainIndex();
  g = up ? (uint8_t)((g + 1u) % 32u) : (uint8_t)((g + 31u) % 32u);
  RADIO_SetGainIndex(g);
}

static void get_sql(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  snprintf(buf, n, "%u", RADIO_SquelchValue());
}

static void change_sql(const MenuItem *item, bool up) {
  (void)item;
  uint8_t v = RADIO_SquelchValue();
  v = up ? (uint8_t)((v + 1u) % 12u) : (uint8_t)((v + 11u) % 12u);
  RADIO_SetSquelchValue(v);
}

static RadioCss css_get(uint8_t setting) {
  switch (setting) {
  case VFO_CSS_RX_DCS:
  case VFO_CSS_RX_CTCSS:
    return RADIO_GetRxCss(gActiveVfo);
  case VFO_CSS_TX_DCS:
  case VFO_CSS_TX_CTCSS:
    return RADIO_GetTxCss(gActiveVfo);
  default:
    return (RadioCss){RADIO_CSS_OFF, 0};
  }
}

static bool css_is_ctcss_item(uint8_t setting) {
  return setting == VFO_CSS_RX_CTCSS || setting == VFO_CSS_TX_CTCSS;
}

static bool css_is_tx_item(uint8_t setting) {
  return setting == VFO_CSS_TX_DCS || setting == VFO_CSS_TX_CTCSS;
}

static bool css_matches_item(RadioCss css, bool ctcss) {
  return ctcss ? css.type == RADIO_CSS_CTCSS
               : (css.type == RADIO_CSS_DCS ||
                  css.type == RADIO_CSS_DCS_INVERTED);
}

static uint16_t css_selection(RadioCss css, bool ctcss) {
  if (ctcss)
    return css.type == RADIO_CSS_CTCSS ? (uint16_t)(css.code + 1u) : 0u;
  if (css.type == RADIO_CSS_DCS)
    return (uint16_t)(css.code + 1u);
  if (css.type == RADIO_CSS_DCS_INVERTED)
    return (uint16_t)(css.code + CSS_DCS_COUNT + 1u);
  return 0u;
}

static void get_css(const MenuItem *item, char *buf, uint8_t n) {
  const bool ctcss = css_is_ctcss_item(item->setting);
  const RadioCss css = css_get(item->setting);
  if (ctcss && css.type == RADIO_CSS_CTCSS) {
    const uint16_t hz10 = CSS_CTCSS_TENTHS_HZ[css.code];
    snprintf(buf, n, "%u.%uHz", (unsigned)(hz10 / 10u),
             (unsigned)(hz10 % 10u));
  } else if (!ctcss &&
             (css.type == RADIO_CSS_DCS ||
              css.type == RADIO_CSS_DCS_INVERTED)) {
    snprintf(buf, n, "D%03o%c", CSS_DCS_Code(css.code),
             css.type == RADIO_CSS_DCS ? 'N' : 'I');
  } else {
    snprintf(buf, n, "Off");
  }
}

static void change_css(const MenuItem *item, bool up) {
  const bool ctcss = css_is_ctcss_item(item->setting);
  const bool tx = css_is_tx_item(item->setting);
  const RadioCss current = css_get(item->setting);
  const uint16_t count =
      ctcss ? (uint16_t)(CSS_CTCSS_COUNT + 1u)
            : (uint16_t)(CSS_DCS_COUNT * 2u + 1u);
  uint16_t selection = css_selection(current, ctcss);
  selection = up ? (uint16_t)((selection + 1u) % count)
                 : (selection ? (uint16_t)(selection - 1u)
                              : (uint16_t)(count - 1u));

  RadioCss next = {RADIO_CSS_OFF, 0};
  if (!selection) {
    if (!css_matches_item(current, ctcss))
      return;
  } else if (ctcss) {
    next.type = RADIO_CSS_CTCSS;
    next.code = (uint8_t)(selection - 1u);
  } else if (selection <= CSS_DCS_COUNT) {
    next.type = RADIO_CSS_DCS;
    next.code = (uint8_t)(selection - 1u);
  } else {
    next.type = RADIO_CSS_DCS_INVERTED;
    next.code = (uint8_t)(selection - CSS_DCS_COUNT - 1u);
  }

  if (tx)
    (void)RADIO_SetTxCss(gActiveVfo, next);
  else
    (void)RADIO_SetRxCss(gActiveVfo, next);
}

static void get_ponmsg(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  const SettingsPowerOnMessage mode = SETTINGS_PowerOnMessageGet();
  const char *const names[] = {"None", "Logo", "Voltage", "All"};
  snprintf(buf, n, "%s",
           mode <= SETTINGS_PONMSG_ALL ? names[mode] : names[0]);
}

static void change_ponmsg(const MenuItem *item, bool up) {
  (void)item;
  SETTINGS_ChangePowerOnMessage(up);
}

static void get_font(const MenuItem *item, char *buf, uint8_t n) {
  (void)item;
  static const char *const names[14] = {
      "Terminus", "Alternate", "7-Segment", "Original",
      "Term Caps", "Alt Caps", "7Seg Caps", "Orig Caps",
      "Term Block", "Alt Block", "7Seg Block", "Orig Block",
      "Minecraft", "Font 14",
  };
  _Static_assert(ARRAY_SIZE(names) == FONT_VARIANT_COUNT,
                 "one menu label per font variant");
  uint8_t variant = SETTINGS_FontVariantGet();
  snprintf(buf, n, "%s", variant < ARRAY_SIZE(names) ? names[variant]
                                                    : names[0]);
}

static void change_font(const MenuItem *item, bool up) {
  (void)item;
  SETTINGS_ChangeFontVariant(up);
}

static const MenuItem vfoItems[] = {
    {.name = "Receiver",
     .get_value_text = get_receiver,
     .change_value = change_receiver},
    {.name = "SetDemo", .get_value_text = get_mod, .change_value = change_mod},
    {.name = "BW", .get_value_text = get_bw, .change_value = change_bw},
    {.name = "W/N", .get_value_text = get_wn, .change_value = change_wn},
    {.name = "Step", .get_value_text = get_step, .change_value = change_step},
    {.name = "Gain", .get_value_text = get_gain, .change_value = change_gain},
    {.name = "Squelch",
     .get_value_text = get_sql,
     .change_value = change_sql},
    {.name = "RxDCS",
     .setting = VFO_CSS_RX_DCS,
     .get_value_text = get_css,
     .change_value = change_css},
    {.name = "RxCTCS",
     .setting = VFO_CSS_RX_CTCSS,
     .get_value_text = get_css,
     .change_value = change_css},
    {.name = "TxDCS",
     .setting = VFO_CSS_TX_DCS,
     .get_value_text = get_css,
     .change_value = change_css},
    {.name = "TxCTCS",
     .setting = VFO_CSS_TX_CTCSS,
     .get_value_text = get_css,
     .change_value = change_css},
    {.name = "POnMsg",
     .get_value_text = get_ponmsg,
     .change_value = change_ponmsg,
     .arrows_change_value = true},
    {.name = "SetFnt",
     .get_value_text = get_font,
     .change_value = change_font,
     .arrows_change_value = true},
};

Menu gVfoMenu = {
    .title = NULL,
    .items = vfoItems,
    .num_items = ARRAY_SIZE(vfoItems),
    .itemHeight = MENU_ITEM_H,
    .x = 0,
    .y = MENU_Y,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT - MENU_Y,
    .border = false,
    .inset = false,
    .title_in_box = false,
};

void VFOMENU_Open(void) {
  s_active = true;
  MENU_Init(&gVfoMenu);
}

void VFOMENU_Close(void) {
  if (!s_active)
    return;
  s_active = false;
  MENU_Deinit();
}

bool VFOMENU_Active(void) { return s_active; }

void VFOMENU_HandleKey(KEY_Code_t key, KEY_State_t event) {
  if (!s_active)
    return;

  /* A/B переключает приёмник, не закрывая меню: дальнейшие правки идут
   * в текущий тракт. */
  if (key == KEY_AB && event == KEY_EVENT_RELEASE) {
    RADIO_NextReceiver();
    return;
  }

  MENU_HandleInput(key, event);

  if (!MENU_IsActive())
    s_active = false;
}

void VFOMENU_Render(void) {
  if (s_active)
    MENU_Render();
}
