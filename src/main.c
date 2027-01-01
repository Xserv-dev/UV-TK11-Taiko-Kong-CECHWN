#include "app/analyser.h"
#include "app/console.h"
#include "app/backlight.h"
#include "app/fc.h"
#include "app/hfscan.h"
#include "app/loot.h"
#include "app/panorama.h"
#include "app/radio.h"
#include "app/rxled.h"
#include "app/save.h"
#include "app/scan.h"
#include "app/settings.h"
#include "app/test.h"
#include "app/torch.h"
#include "app/vfo.h"
#include "cache.h"
#include "clk.h"
#include "driver/battery.h"
#include "driver/debug.h"
#include "driver/keyboard.h"
#include "driver/power.h"
#include "driver/spi.h"
#include "driver/st7565.h"
#include "driver/systick.h"
#include "gpio.h"
#include "irqs.h"
#include "misc.h"
#include "spi_flash.h"
#include "timer.h"
#include "type.h"
#include "uart.h"
#include "ui/graphics.h"
#include "watchdog.h"

#define RSSI_PERIOD_MS 500
#define CAL_ADDR 0x090000u
#define CAL_LEN 0x11000u
/* The matrix is scanned only while the key is pressed.; 40 us = ~25 kHz,
 * harmonica. There's no scan at all. — nucleus WFI. */
#define SCAN_PERIOD_US 40u
/* B9/B8 (I2C RDA) lofty; once 10 ms drop them short, if
 * pinch (MENU/LEFT/1/2/...). */
#define IDLE_POLL_MS 10u

static bool g_ui_dirty;
static uint32_t g_last_keyboard_ms;
static uint32_t g_last_idle_ms;
static uint32_t g_last_idle_poll_ms;
static volatile bool g_scan_due;
static bool g_scan_timer_on;

void UI_RequestRedraw(void) { g_ui_dirty = true; }

/* Calibration dump (0x090000..0x0A0FFF) debugging UART.
 * Launch: retain `*` switch-on. Accept: stty -F /dev/ttyUSB0
 * 115200 raw -echo; cat /dev/ttyUSB0 > cal.bin */
static void cal_dump(void) {
  static uint8_t buf[256];
  const uint32_t base = CAL_ADDR;
  const uint32_t len = CAL_LEN;

  SpiFlashInfoInit();
  debug_println("[cal] BEGIN 0x090000 0x11000");
  for (uint32_t off = 0; off < len; off += sizeof(buf)) {
    uint32_t n = len - off;
    if (n > sizeof(buf))
      n = sizeof(buf);
    if (SpiFlashRead(base + off, buf, n) != 0) {
      debug_println("[cal] READ ERR");
      return;
    }
    BuartSend(buf, n);
  }
  debug_println("\r\n[cal] END");
}

static void on_key(KEY_Code_t key, KEY_State_t event) {
  if (event == KEY_EVENT_PRESS)
    BL_Activity();
  if (TEST_Active())
    TEST_HandleKey(key, event);
  else if (HFSCAN_IsActive())
    HFSCAN_HandleKey(key, event);
  else if (LOOT_IsActive())
    LOOT_HandleKey(key, event);
  else if (FC_IsActive())
    FC_HandleKey(key, event);
  else if (ANALYSER_IsActive())
    ANALYSER_HandleKey(key, event);
  else if (SCAN_UiActive())
    SCAN_HandleKey(key, event);
  else
    VFO_HandleKey(key, event);
  g_ui_dirty = true;
}

void TIMER0_Handler(void) {
  Timer0IntClr();
  g_scan_due = true;
}

static void scan_timer_start(void) {
  if (!g_scan_timer_on) {
    ClkModuleEn(TIMER0_CLK_EN);
    NVIC_SetPriority(TMR0_IRQn, IRQ_PRIO_LOWEST);
    NVIC_ClearPendingIRQ(TMR0_IRQn);
    NVIC_EnableIRQ(TMR0_IRQn);
    g_scan_timer_on = true;
  }
  Timer0IntClr();
  Timer0Set(SCAN_PERIOD_US);
}

static void scan_timer_stop(void) {
  if (!g_scan_timer_on)
    return;
  NVIC_DisableIRQ(TMR0_IRQn);
  Timer0Close();
  Timer0IntClr();
  g_scan_timer_on = false;
  g_scan_due = false;
}

void BUART_Handler(void) {
  BuartIOctl(UART_IOCTL_RXINT_CLR, 0);
  BuartIOctl(UART_IOCTL_TXINT_CLR, 0);
  BuartIOctl(UART_IOCTL_RX_ERR_INT_CLR, 0);
}

/* SDK __udelay() counts as iterative loops_per_tick, calibrated
 * 96 MHz. In transition to 48 MHz It needs to be halved., otherwise
 * __udelay (VCO-calibration, dwell scanner) will be twice as long. */
extern uint32_t loops_per_tick;

int main(void) {
  WdgDis();
  /* Core/periphery 96 -> 48 MHz: system-clock divider.
   * Do until systick/UART/SPI/Timer1, So that their timings are counted from
   * 48 MHz (BuartInit/Timer1Set/SpiMasterInit frequency Clk-API). */
  if (ClkModuleDivGet() == 1u) {
    ClkModuleDivSet(2u);
    loops_per_tick /= 2u;
  }
  ClkModuleGateEn(GPIO_CLK_GATE_EN);
  systick_init();
  CacheInit();

  debug_init();
  debug_println("");
  debug_println("[tk11] boot: uart up");
  debug_hex("[clk] div", ClkModuleDivGet());
  debug_hex("[clk] mode", ClkCurrentClkModeGet());
  debug_hex("[clk] hz", ClkGetCurrentSysClkFreq());

  ST7565_Init();
  debug_println("[tk11] lcd init ok");

  /* Backlighting (A12) shimmer: call out ST7565_Init (pinmukse SPIM). */
  BL_Init();
  debug_println("[tk11] backlight init");

  /* Lantern (GPIOC14) default. */
  TORCH_Init();
  debug_println("[tk11] torch off");

  /* Green. RX_LED (GPIOC13) — loudspeaker. */
  RXLED_Init();

  /* AUDIO_PA_EN: GPIO_C11 (pin 48) — audio-booster. Starting with
   * switched off PA: radio.c lift him up, When the sound is real. */
  GpioClrRegBits(GPIO_C_IE, GPIOC11);
  GpioSetRegBits(GPIO_C_OE, GPIOC11);
  GpioClrRegBits(GPIO_C_OUTDS, GPIOC11);
  GpioClrRegBits(GPIO_C_OUT, GPIOC11);
  debug_println("[tk11] audio pa off");

  /* A10/A11 — GPIO outputs for CS0/CS1 BK-chip */
  GpioClrRegBits(GPIO_A_IE, GPIOA10 | GPIOA11);
  GpioSetRegBits(GPIO_A_OE, GPIOA10 | GPIOA11);
  GpioSetRegBits(GPIO_A_OUT, GPIOA10 | GPIOA11);
  SPI_Bk4819Init();
  keyboard_init(on_key);

  /* Diagnostics: retain `*` switch-on, drop off. */
  for (uint8_t i = 0; i < 40; i++) {
    delay_ms(1);
    keyboard_tick(systick_ms());
  }
  if (keyboard_is_pressed(KEY_STAR))
    cal_dump();

  /* UART RX: later keyboard_init(), otherwise A24 remain GPIO. */
  CONSOLE_Init();

  /* DPLL -> RC48: savings PLL. UART cross-count (centimeter.
   * POWER_DpllOff), All modules are initialized to 48 MHz RC. */
  if (POWER_DpllOff())
    debug_println("[clk] dpll off, rc48");
  else
    debug_println("[clk] dpll off failed");

  RADIO_Init();
  /* Settings and VFO from SPI NOR (A/B-sector flash). */
  SAVE_Init();
  SETTINGS_Init();
  /* Battery: calibration SAR ADC reading B25 (later flash-initialization). */
  BATTERY_Init();
  /* Bright on the start, subsidence BL time (k1-fw). */
  BL_Activity();
  RADIO_Poll();
  debug_println("[tk11] vfo ready");

  g_ui_dirty = true;
  uint32_t next_rssi = systick_ms();
  uint32_t next_batt = systick_ms();
  /* Not 0: absolute zero is not guaranteed (ms_ticks — uint32), comparison
   * along (int32_t) The difference in importance gives «not yet». */
  uint32_t next_scan_draw = systick_ms();
  g_last_keyboard_ms = systick_ms();
  g_last_idle_poll_ms = systick_ms();
  g_scan_due = true;

  for (;;) {
    uint32_t now = systick_ms();
    if (keyboard_take_wake()) {
      keyboard_idle_disarm();
      g_scan_due = true;
    }
    if (g_scan_due) {
      g_scan_due = false;
      /* Period 40 us from the moment of restarting, not
       * scan: Otherwise, the scan stretches and harmonics go into sound.. */
      if (g_scan_timer_on) {
        Timer0IntClr();
        Timer0Set(SCAN_PERIOD_US);
      }
      keyboard_idle_disarm();
      keyboard_scan(now);
      if (keyboard_matrix_busy()) {
        if (!g_scan_timer_on)
          scan_timer_start();
      } else {
        scan_timer_stop();
        if (!keyboard_idle_arm()) {
          g_scan_due = true;
          scan_timer_start();
        }
      }
    }
    if (now != g_last_keyboard_ms) {
      g_last_keyboard_ms = now;
      keyboard_ptt(now);
    }
    CONSOLE_Poll();
    SAVE_Poll(now);
    BL_Poll(now);
    /* Battery (B25): once 1 on, redrawing only when changing. */
    if ((int32_t)(now - next_batt) >= 0) {
      next_batt = now + 1000u;
      uint16_t prev = gBatteryVoltage;
      BATTERY_Update();
      if (gBatteryVoltage != prev)
        g_ui_dirty = true;
    }
    if (TEST_Active()) {
      TEST_Update();
      if (TEST_TakeDirty())
        g_ui_dirty = true;
    } else if (HFSCAN_IsActive()) {
      HFSCAN_Update();
      if (HFSCAN_TakeDirty())
        g_ui_dirty = true;
    } else if (LOOT_IsActive()) {
      if (RADIO_RssiUpdatesEnabled() && (int32_t)(now - next_rssi) >= 0) {
        next_rssi = now + RSSI_PERIOD_MS;
        RADIO_Poll();
        g_ui_dirty = true;
      }
    } else if (FC_IsActive()) {
      FC_Update();
      if (FC_TakeDirty()) {
        g_ui_dirty = true;
        ST7565_ForceFullRedraw();
      }
    } else if (ANALYSER_IsActive()) {
      ANALYSER_Update();
    } else if (SCAN_UiActive()) {
      SCAN_Update();
      bool redraw = SCAN_TakeDirty();
      now = systick_ms();
      if ((int32_t)(now - next_scan_draw) >= 0) {
        next_scan_draw = now + 500u;
        redraw = true;
      }
      if (redraw) {
        g_ui_dirty = true;
        ST7565_ForceFullRedraw();
      }
    } else {
      if (PANORAMA_Active())
        PANORAMA_Update();
      if (RADIO_RssiUpdatesEnabled() && (int32_t)(now - next_rssi) >= 0) {
        next_rssi = now + RSSI_PERIOD_MS;
        RADIO_Poll();
        g_ui_dirty = true;
      }
    }

    if (g_ui_dirty) {
      g_ui_dirty = false;
      if (TEST_Active())
        TEST_Render();
      else if (HFSCAN_IsActive())
        HFSCAN_Render();
      else if (LOOT_IsActive())
        LOOT_Render();
      else if (FC_IsActive())
        FC_Render();
      else if (ANALYSER_IsActive())
        ANALYSER_Render();
      else if (SCAN_UiActive())
        SCAN_Render();
      else
        VFO_Render();
    }

    /* Alone. B9/B8 (I2C RDA) high, others KEY_OUT lowly; KEY_IN on
     * negedge sparkle WFI. Once 1 ms transfer idle (RDA/SPI could
     * lift up B5/B4), once 10 ms short-cut B9/B8 keyboard
     * column. */
    if (!keyboard_matrix_busy() && now != g_last_idle_ms) {
      g_last_idle_ms = now;
      if (!keyboard_idle_arm()) {
        g_scan_due = true;
        scan_timer_start();
      } else if ((uint32_t)(now - g_last_idle_poll_ms) >= IDLE_POLL_MS) {
        g_last_idle_poll_ms = now;
        if (keyboard_idle_poll()) {
          g_scan_due = true;
          scan_timer_start();
        }
      }
    }
    __WFI();
  }
}
