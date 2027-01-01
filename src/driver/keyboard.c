#include "keyboard.h"
#include "adc.h"
#include "gpio.h"
#include "irqs.h"

/* Keyboard matrix TK11 (centimeter. tk11-v3sch.pdf), iron-tested:
 *
 * KEY_OUT1..4 — pole, low-level:
 *   OUT1=B9  pole  # 0 * EXIT (bottom-up)
 *   OUT2=B8                 9 6 3 >
 *   OUT3=B6                 8 5 2 <
 *   OUT4=B5                 7 4 1 MENU
 *   OUT5=B4  top-row V/M A/B BAND (4-No button.)
 *
 * KEY_IN1..4 — bottom-up, lift-up:
 *   IN1=B20, IN2=B21, IN3=B22, IN4=B26
 *
 * B5/B4 simultaneously BK4819 CLK/SDA. Bye. CS both chips are high,
 * scanning; After the scan, the lines return to a high level.
 * (SPI_Bk4819Select lower CLK pre-transaction).
 */
#define PIN_SCAN_MASK (GPIOB9 | GPIOB8 | GPIOB6 | GPIOB5 | GPIOB4)
#define PIN_READ_MASK (GPIOB20 | GPIOB21 | GPIOB22 | GPIOB26)
#define PIN_PTT GPIOB24
/* Second PTT (K23) comes through R144 same PTT-knot, gives
 * divider R43/R144 (~1.05 In) straight 0 In. */
#define PIN_PTT2 GPIOA24

/* Scan chases every cycle, Let his harmonics go beyond sound.. But
 * GpioSet/ClrRegBits go through 32 batter — It's a brake.. Write.
 * straight through bit-band (single atomic store pin). */
#define GPIO_B_OUT_ADDR 0x4000202Cu
#define BB_OUT(bit)                                                            \
  (*(volatile uint32_t *)(0x42000000u +                                        \
                          ((GPIO_B_OUT_ADDR - 0x40000000u) << 5) +             \
                          ((uint32_t)(bit) << 2)))

/* Order as well. scan_pin: OUT1=B9, OUT2=B8, OUT3=B6, OUT4=B5, OUT5=B4. */
static const uint8_t scan_bit[5] = {9, 8, 6, 5, 4};
static const uint32_t read_pin[4] = {GPIOB20, GPIOB21, GPIOB22, GPIOB26};

/* Tested on iron.: OUT1..4 — pole,
 * IN1..4 — top-down (MENU, 1, 4, 7); OUT5 — top-row
 * A/B,V/M,BAND (A/B and V/M This board is mixed up.). */
static const KEY_Code_t g_keymap[5][4] = {
    {KEY_MENU, KEY_1, KEY_4, KEY_7},
    {KEY_LEFT, KEY_2, KEY_5, KEY_8},
    {KEY_RIGHT, KEY_3, KEY_6, KEY_9},
    {KEY_EXIT, KEY_STAR, KEY_0, KEY_HASH},
    {KEY_VM, KEY_AB, KEY_BAND, KEY_NONE},
};

/* K21/K22 plugged in KEY_IN1/KEY_IN2 (matrixless). */
static const KEY_Code_t g_side_map[4] = {KEY_SIDE1, KEY_SIDE2, KEY_NONE,
                                         KEY_NONE};

const char *KEY_NAMES[] = {
    [KEY_NONE] = "NONE",   [KEY_MENU] = "MENU", [KEY_LEFT] = "LEFT",
    [KEY_RIGHT] = "RIGHT", [KEY_EXIT] = "EXIT", [KEY_AB] = "A/B",
    [KEY_VM] = "V/M",      [KEY_BAND] = "BAND", [KEY_0] = "0",
    [KEY_1] = "1",         [KEY_2] = "2",       [KEY_3] = "3",
    [KEY_4] = "4",         [KEY_5] = "5",       [KEY_6] = "6",
    [KEY_7] = "7",         [KEY_8] = "8",       [KEY_9] = "9",
    [KEY_STAR] = "*",      [KEY_HASH] = "#",    [KEY_SIDE1] = "SIDE1",
    [KEY_SIDE2] = "SIDE2", [KEY_PTT] = "PTT1",  [KEY_PTT2] = "PTT2",
};

typedef enum {
  STATE_IDLE,
  STATE_DEBOUNCE,
  STATE_PRESSED,
  STATE_HOLD,
  STATE_RELEASE_DEBOUNCE,
} key_state_t;

typedef struct {
  key_state_t state;
  uint32_t timestamp;
  uint32_t repeat_timestamp;
  bool physical_state;
  bool long_fired;
} key_context_t;

/* B24 = ADC channel 7. Straight PTT lender ~0 In, PTT through R144 — ~1.05 In,
 * let go — ~3.3 In. We use raw. 12-bit-value (0..4095). */
#define PTT_ADC_DIRECT_MAX 512
#define PTT_ADC_DIV_MAX 2600

static key_context_t g_keys[KEY_COUNT];
static key_event_callback_t g_callback;
static uint16_t g_ptt_raw;
static key_timing_config_t g_timing;
static volatile bool s_key_wake;

static inline void scan_settle(void) {
  /* ~2 us: lift 70 uA line up ~1 us. It used to be a cycle.
   * on volatile-counter (~30 us), from-What did the scan go for? ~3 kHz and
   * his harmonica was heard. */
  for (uint32_t i = 0; i < 32; i++)
    __asm volatile("nop");
}

static inline uint32_t read_pressed(void) {
  return ~GpioGetReg(GPIO_B_IN) & PIN_READ_MASK;
}

static uint32_t read_stable(void) {
  uint32_t value = read_pressed();
  for (uint8_t i = 0; i < 3; i++) {
    scan_settle();
    uint32_t next = read_pressed();
    if (next == value)
      return value;
    value = next;
  }
  return value;
}

static inline void scan_lines_all_high(void) {
  for (uint8_t i = 0; i < 5; i++)
    BB_OUT(scan_bit[i]) = 1;
}

static inline void scan_lines_all_low(void) {
  for (uint8_t i = 0; i < 5; i++)
    BB_OUT(scan_bit[i]) = 0;
}

/* Alone. B9/B8 (SCL/SDA RDA5807) high: external 10To the suspenders.
 * drag out ~0.66 mA. Other columns are low. Column keys B9/B8
 * do not wake negedge — they catch a short pulse keyboard_idle_poll(). */
static inline void scan_lines_idle(void) {
  BB_OUT(scan_bit[1]) = 1; /* SDA high, while SCL low — without START/STOP */
  BB_OUT(scan_bit[0]) = 1;
  BB_OUT(scan_bit[2]) = 0;
  BB_OUT(scan_bit[3]) = 0;
  BB_OUT(scan_bit[4]) = 0;
}

static KEY_Code_t scan_matrix(void) {
  /* First. side-keys: No line goes down.. */
  scan_lines_all_high();
  uint32_t pressed = read_stable();
  for (uint8_t col = 0; col < 4; col++) {
    if (pressed & read_pin[col])
      return g_side_map[col];
  }

  for (uint8_t row = 0; row < 5; row++) {
    scan_lines_all_high();
    /* OUT2 = I2C SDA (RDA5807), OUT1 = I2C SCL. Don't let the scan out.
     * START (SDA downward SCL), drop first SCL. keyboard
     * column OUT1 It has already been found and will return the result.. */
    if (row == 1) {
      /* SCL (B9) downhill SDA (B8): fast bit-band
       * notebook RDA5807 see START. */
      BB_OUT(scan_bit[0]) = 0;
      scan_settle();
    }
    BB_OUT(scan_bit[row]) = 0;
    pressed = read_stable();

    for (uint8_t col = 0; col < 4; col++) {
      if (pressed & read_pin[col])
        return g_keymap[row][col];
    }
  }

  scan_lines_all_high();
  return KEY_NONE;
}

static void scan_ptt(bool *ptt, bool *ptt2) {
  uint16_t raw = SarAdcChannelGetValue(ADC_CHANNEL_B24);
  g_ptt_raw = raw;
  /* PTT1 (K23, divider) ≈ 1337, PTT2 (key) ≈ 11. */
  *ptt = raw >= PTT_ADC_DIRECT_MAX && raw < PTT_ADC_DIV_MAX;
  *ptt2 = raw < PTT_ADC_DIRECT_MAX;
}

static void emit(KEY_Code_t key, KEY_State_t event) {
  if (g_callback)
    g_callback(key, event);
}

static void process_key(KEY_Code_t key, bool pressed, uint32_t now_ms) {
  key_context_t *ctx = &g_keys[key];

  switch (ctx->state) {
  case STATE_IDLE:
    if (pressed) {
      ctx->state = STATE_DEBOUNCE;
      ctx->timestamp = now_ms;
    }
    break;

  case STATE_DEBOUNCE:
    if (!pressed) {
      ctx->state = STATE_IDLE;
    } else if ((now_ms - ctx->timestamp) >= g_timing.debounce_ms) {
      ctx->state = STATE_PRESSED;
      ctx->timestamp = now_ms;
      ctx->long_fired = false;
      emit(key, KEY_EVENT_PRESS);
    }
    break;

  case STATE_PRESSED:
    if (!pressed) {
      ctx->state = STATE_RELEASE_DEBOUNCE;
      ctx->timestamp = now_ms;
    } else if (g_timing.hold_delay_ms > 0 &&
               (now_ms - ctx->timestamp) >= g_timing.hold_delay_ms) {
      ctx->state = STATE_HOLD;
      ctx->long_fired = true;
      ctx->repeat_timestamp = now_ms;
      emit(key, KEY_EVENT_HOLD);
    }
    break;

  case STATE_HOLD:
    if (!pressed) {
      ctx->state = STATE_RELEASE_DEBOUNCE;
      ctx->timestamp = now_ms;
    } else if (g_timing.repeat_enabled &&
               (now_ms - ctx->repeat_timestamp) >= g_timing.repeat_delay_ms) {
      ctx->repeat_timestamp = now_ms;
      emit(key, KEY_EVENT_REPEAT);
    }
    break;

  case STATE_RELEASE_DEBOUNCE:
    if (pressed) {
      ctx->state = STATE_PRESSED;
      ctx->timestamp = now_ms;
    } else if ((now_ms - ctx->timestamp) >= g_timing.debounce_ms) {
      ctx->state = STATE_IDLE;
      if (!ctx->long_fired || key == KEY_PTT || key == KEY_PTT2)
        emit(key, KEY_EVENT_RELEASE);
      ctx->long_fired = false;
    }
    break;
  }

  ctx->physical_state = pressed;
}

void keyboard_init(key_event_callback_t callback) {
  g_callback = callback;
  g_timing = keyboard_get_default_timing();

  /* KEY_IN — top-up. */
  GpioClrRegBits(GPIO_B_OE, PIN_READ_MASK);
  GpioSetRegBits(GPIO_B_IE, PIN_READ_MASK);
  GpioClrRegBits(GPIO_B_PU, PIN_READ_MASK);
  GpioClrRegBits(GPIO_B_PD, PIN_READ_MASK);
  GpioSetRegBits(GPIO_B_DS, PIN_READ_MASK); /* pull-up ~70uA */

  /* PTT: B24 — ADC-channel 7, divisor R43/R144. */
  SarAdcGpioSel(ADC_CHANNEL_B24);

  /* A24/U1_RXD — kick back GPIO liftless, load off
   * divider PTT (key K23 passing R144/R14). */
  GpioBuartRxIoConfig(RESTORE_TO_GENERAL_IO);
  GpioClrRegBits(GPIO_A_OE, PIN_PTT2);
  GpioSetRegBits(GPIO_A_IE, PIN_PTT2);
  GpioSetRegBits(GPIO_A_PU, PIN_PTT2); /* no pull */
  GpioClrRegBits(GPIO_A_PD, PIN_PTT2);

  /* KEY_OUT — exits, resting. 8 mA (OUTDS=0): slower
   * fronts, less RF-jamming RF/audio (B8/B9 split I2C RDA5807). */
  GpioClrRegBits(GPIO_B_IE, PIN_SCAN_MASK);
  GpioSetRegBits(GPIO_B_OE, PIN_SCAN_MASK);
  GpioClrRegBits(GPIO_B_OUTDS, PIN_SCAN_MASK);
  scan_lines_all_high();

  /* KEY_IN can wake the nucleus WFI: quietly KEY_OUT grounded,
   * pressing any key pulls the corresponding input down (neg edge). */
  NVIC_SetPriority(GPIO_IRQn, IRQ_PRIO_LOWEST);
  NVIC_ClearPendingIRQ(GPIO_IRQn);
  NVIC_EnableIRQ(GPIO_IRQn);

  for (uint8_t i = 0; i < KEY_COUNT; i++) {
    g_keys[i].state = STATE_IDLE;
    g_keys[i].timestamp = 0;
    g_keys[i].repeat_timestamp = 0;
    g_keys[i].physical_state = false;
    g_keys[i].long_fired = false;
  }
}

key_timing_config_t keyboard_get_default_timing(void) {
  key_timing_config_t config = {
      .debounce_ms = 20,
      .hold_delay_ms = 500,
      .repeat_delay_ms = 60,
      .repeat_enabled = true,
  };
  return config;
}

void keyboard_set_timing(const key_timing_config_t *config) {
  if (config)
    g_timing = *config;
}

void keyboard_scan(uint32_t now_ms) {
  KEY_Code_t matrix_key = scan_matrix();

  for (uint8_t row = 0; row < 5; row++) {
    for (uint8_t col = 0; col < 4; col++) {
      KEY_Code_t key = g_keymap[row][col];
      if (key != KEY_NONE)
        process_key(key, key == matrix_key, now_ms);
    }
  }

  for (uint8_t col = 0; col < 4; col++) {
    KEY_Code_t key = g_side_map[col];
    if (key != KEY_NONE)
      process_key(key, key == matrix_key, now_ms);
  }
}

void keyboard_ptt(uint32_t now_ms) {
  bool ptt, ptt2;
  scan_ptt(&ptt, &ptt2);
  process_key(KEY_PTT, ptt, now_ms);
  process_key(KEY_PTT2, ptt2, now_ms);
}

void keyboard_tick(uint32_t now_ms) {
  keyboard_scan(now_ms);
  keyboard_ptt(now_ms);
}

/* --- WFI: keyboard --- */

void GPIO_Handler(void) {
  for (uint8_t i = 0; i < 4; i++) {
    GpioIntDis(GPIO_B_INT, read_pin[i]);
    GpioIntClr(GPIO_B_INT, read_pin[i]);
  }
  s_key_wake = true;
}

bool keyboard_take_wake(void) {
  bool wake = s_key_wake;
  s_key_wake = false;
  return wake;
}

void keyboard_idle_disarm(void) {
  for (uint8_t i = 0; i < 4; i++) {
    GpioIntDis(GPIO_B_INT, read_pin[i]);
    GpioIntClr(GPIO_B_INT, read_pin[i]);
  }
}

/* Alone. B9/B8 high, others KEY_OUT lowly; negedge on KEY_IN wake-up
 * core. Returns. false, if the key is already pressed (Then you need a regular scan.). */
bool keyboard_idle_arm(void) {
  scan_lines_idle();
  scan_settle();
  keyboard_idle_disarm();

  for (uint8_t i = 0; i < 4; i++)
    GpioIntEn(GPIO_B_INT, read_pin[i], GPIO_NEG_EDGE_TRIGGER);

  if (read_pressed() != 0u) {
    keyboard_idle_disarm();
    return false;
  }
  return true;
}

/* Lower briefly SCL/SDA (first SCL, later SDA — without START), check out
 * strings and return lines high. So column keys. B9/B8 flatten
 * permanent 0.66 mA suspender. */
bool keyboard_idle_poll(void) {
  BB_OUT(scan_bit[0]) = 0;
  scan_settle();
  BB_OUT(scan_bit[1]) = 0;
  scan_settle();

  bool pressed = read_pressed() != 0u;

  BB_OUT(scan_bit[1]) = 1;
  scan_settle();
  BB_OUT(scan_bit[0]) = 1;
  return pressed;
}

/* Is there an active matrix key?/rattle. PTT doesn't come in: his ADC
 * interrogate 1 ms and does not require frequent matrix scanning. */
bool keyboard_matrix_busy(void) {
  for (uint8_t i = 0; i < KEY_COUNT; i++) {
    if (i == KEY_PTT || i == KEY_PTT2)
      continue;
    if (g_keys[i].state != STATE_IDLE || g_keys[i].physical_state)
      return true;
  }
  return false;
}

uint16_t keyboard_ptt_raw(void) { return g_ptt_raw; }

bool keyboard_is_pressed(KEY_Code_t key) {
  if (key >= KEY_COUNT)
    return false;
  return g_keys[key].physical_state;
}
