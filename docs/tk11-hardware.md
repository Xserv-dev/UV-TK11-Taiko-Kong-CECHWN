# TK11 — Hardware, Converter, and Calibration Details

Reference companion to `AGENTS.md`, kept separate to avoid bloating AGENTS.md
(which is loaded in every session). Verified against `tk11-v3sch.pdf` and a NOR dump.

## RF Chips and VFOs

- **U201 = BK4829**, SCN = `1_4829_EN` (AP8048 pin 20 = GPIO_A10) = **CS0 = RX0 = VFO A**.
- **U200 = BK4819N**, SCN = `2_4829_EN` (AP8048 pin 21 = GPIO_A11) = **CS1 = RX1 = VFO B**.
- Shared `SCK=B5`, `SDATA=B4`, separate SCN pins (CS low = selected).
- Frequency `REG_38/39`, units **10 Hz**: `f_Hz = ((REG_39<<16)|REG_38)*10`.
- VFO A and VFO B are independent: each has its own frequency, filter, modulation,
  bandwidth, step, and squelch.

### GPIO (REG_33) Pin Mapping (Verified Against the Netlist)

RX0 / U201 / BK4829:

| pin | GPIO | net |
|-----|------|-----|
| 28 | GPIO0 | `430_RF1` |
| 29 | GPIO1 | `5T_EN` |
| 30 | GPIO2 | `5R_EN` |
| 31 | GPIO3 | `RF_5UC` |
| 32 | GPIO4 | `RF_5VC` |
| 1  | GPIO5 | `150_RF1` |
| 2  | GPIO6 | `CDCSS` (input, output disabled: bit14=1) |
| 15 | LNAIN | `RF_IN1` |

RX1 / U200 / BK4819N:

| pin | GPIO | net |
|-----|------|-----|
| 28 | GPIO0 | `50RC` |
| 29 | GPIO1 | `600RC` |
| 30 | GPIO2 | `RF_30EN` |
| 31 | GPIO3 | `800RC` |
| 32 | GPIO4 | `SW/MW` |
| 1  | GPIO5 | `150_RF2` |
| 2  | GPIO6 | `430_RF2` |
| 15 | LNAIN | `RF_IN2` |
| 17 | RF OUT | `LO_IN` through C259 100pF → HF mixer |
| 18 | VRAMP | R200 → AGC |

`REG_33`: bits 0..6 = GPIO output level, bits 8..14 = output disable.
Base: RX0 = `0xC000 | 5R_EN(bit2)` = `0xC004`; RX1 = `0x8000`.
Do not modify `5T_EN` during RX.

### Analog Transmit

- PTT1/PTT2 enable FM transmission on the active BK/VFO. `Settings → Radio →
  SetTxM` selects DE HAM (28.00–29.70, 144–146, and 430–440 MHz;
  10 kHz guard band plus the 16 PMR446 channel centers), PMR446 (only those
  16 channel centers at 12.5 kHz spacing), Freenet (8 channel centers at
  12.5 kHz spacing), or Off. DE HAM is the default, including for existing
  settings. TX is blocked outside the selected profile; there is no all-band
  unlock mode.
- The PMR446/Freenet profiles only restrict frequency and do not certify the TK11
  for the power, antenna, and service requirements of those bands. TX power is
  not calibrated; test with a dummy load before on-air use.
- TX asserts RX0 GPIO1 (`5T_EN`) and switches the selected BK to TX. PA bias is
  set to the minimum (`0`) because TX power is not calibrated by this firmware.
  The RF output has not been verified on hardware; use a dummy load and suitable
  measurement equipment before on-air operation.
- Bicolor indicator: green RX on GPIOC13 when the squelch is open, red TX on
  GPIOC12 during transmission. The green RX indicator is off during TX.

### Verified States (−48.5 dBm Generator)

- 150 MHz: RX0 `0xC034`, RX1 `0x8020`.
- 430 MHz: RX0 `0xC01D`, RX1 `0x8040` (requires **both** supplies `RF_5UC`+`RF_5VC`);
  RSSI at 434 MHz ≈ −59 dBm.
- At 172.3 MHz, **F430 is stronger than F150** on RX0; at 260.65 MHz, RX0 works
  well with F430 and RX1 with F50.
- The reason is overlapping response curves. F430 is a wide low-pass filter
  (L401 15 nH + C716/C715/C717) that passes HF; F150 is a narrow ~144 MHz BPF;
  F50 (`50RC`) is also wide. Therefore, the “best” filter depends on frequency
  and receiver. The firmware selects it automatically (`RADIO_ScanFilter`);
  see “RF Filter Responses” below.
- The filter sets differ: RX0 (A) — only **150/430** (RXV supply + PIN);
  RX1 (B) — **SW/MW, 30, 50, 150, 430, 600, 800**.
- The varactor-filter supply for RX1 (`RF_5VC`/`RF_5UC`) comes from RX0, so RX0
  GPIO bits are combined with the requirements of VFO B.

## RF-Filter Responses (tinySA, 2026-12)

Method: tinySA ZS406 Ultra+ in **LOW OUTPUT** mode, FM (1 kHz tone,
3 kHz deviation), **−45 dBm** output level, and a **30 dB** external attenuator
→ approximately **−75 dBm** at the TK11 antenna input. The radio is in TEST,
with a VCO-calibration pulse (`REG_30`) at every point and RSSI read after
settling. Grid: 20–1300 MHz in 10 MHz steps (+ 100/110), with each filter
enabled and disabled. **Two raw RSSI units = 1 dB.**
Tables show loss relative to the best filter at that frequency (0 = best,
`—` = no signal).

### Automatic Filter (`RADIO_ScanFilter`)

| Frequency | RX0 (A) | RX1 (B) |
|---|---|---|
| <1.8 MHz | F430* | SW/MW |
| 1.8–32 MHz | F430* | 30 |
| 32–255 MHz | F430 | 600 |
| 255–590 MHz | F430 | 50 |
| 590–760 MHz | F430 | 600** |
| 760–900 MHz | F430 | 800 |
| 900–1150 MHz | F430 | 50 |
| 1150–1300 MHz | F430 | 800 |

\* Below 18 MHz, `apply_hf()` overrides the `REG_33` bits.
\** This section is currently blind; it needs a 600 MHz downconverter
(see “Known Issues”).

### RX1 (B) Loss Relative to the Best Filter, dB

| MHz | SW | 30 | 50 | 150 | 430 | 600 | 800 |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 100 | 10 | 7 | 8 | 8 | 24 | **0** | 10 |
| 140 | 10 | 10 | 20 | 10 | 10 | **0** | **0** |
| 150 | **0** | **0** | 10 | **0** | **0** | **0** | 8 |
| 200 | 16 | 14 | 26 | 14 | 14 | **0** | 22 |
| 260 | 16 | 16 | **0** | 16 | 16 | 10 | 24 |
| 300 | 15 | 14 | **0** | 14 | 15 | 12 | 25 |
| 400 | 18 | 16 | **0** | 17 | 17 | 32 | 31 |
| 500 | 18 | 16 | **0** | 18 | 18 | 32 | 17 |
| 580 | 10 | 8 | **0** | 8 | 8 | 8 | 7 |
| 770 | 7 | 8 | 1 | 6 | 6 | 2 | **0** |
| 800 | 9 | 11 | 11 | 10 | 10 | 6 | **0** |
| 900 | 8 | 8 | **0** | 8 | 8 | 6 | **0** |
| 1000 | 4 | 4 | **0** | 4 | 4 | 4 | 10 |
| 1100 | 6 | 5 | **0** | 5 | 6 | 6 | 1 |
| 1200 | 10 | 9 | 2 | 10 | 10 | 18 | **0** |

Observations for B:

- **F600** is best or tied at 32–255 MHz (winning by 7–24 dB over the others at
  100 MHz), as well as at 770–800 MHz and 950–1050 MHz.
- **F50** is clearly dominant at 255–590 MHz (winning by 8–32 dB at 260–580 MHz)
  and 900–1150 MHz; it is the widest of the “medium” filters.
- **F800** wins at 760–900 MHz (by 6–11 dB at 770–900 MHz) and 1200–1300 MHz.
- **SW/MW, 30, 150, 430** are wide and close to one another; at 120–220 MHz and
  950–1100 MHz, the difference is 0–2 dB, while below 120 MHz and above
  1100 MHz it is 10–26 dB.
- At 590–760 MHz, all filters are equally blind (no signal on any of them);
  this is not a filter issue but a missing receive path.

### RX0 (A): F150 versus F430

| MHz | 40 | 60 | 100 | 140 | 145.5 | 200 | 300 | 433.5 | 500 | 800 | 1000 | 1200 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| F150 loss, dB | 26 | 52 | 40 | 54 | 51 | 46 | 28 | 24 | 42 | 27 | 36 | 22 |
| F430 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

**F150 is a narrow ~144 MHz BPF; without varactor calibration it is deeply
attenuated** (−47 to −54 dB at 140–150 MHz). Therefore RX0 always uses F430;
F150 provides no advantage anywhere in the 40–1300 MHz range.

### Automatic-Filter Test (ON/OFF, raw RSSI)

| MHz | A ON/OFF | B ON/OFF |
|---:|---|---|
| 40 | 135/75 | 167/106 |
| 100 | 191/95 | 223/122 |
| 145.5 | 178/72 | 217/105 |
| 433.5 | 170/64 | 195/92 |
| 800 | 149/74 | 178/83 |
| 1000 | 166/84 | 175/84 |

With a signal, `n=8, g=0`; without it, `n≈55, g≈80`. The automatic-filter
threshold is computed from relative RSSI. For absolute meter calibration, see
“Known Issues” in `AGENTS.md`: `raw/2-160` is accurate at 145 MHz (RX0) and
approximately 800 MHz (RX1), but RX0 reads 5–23 dB high at 100/433/800/1000 MHz,
while RX1 reads 21–7 dB low at 100/145/433/500 MHz.

### Scan and VCO

`RADIO_VfoTune()` must send a VCO-calibration pulse (`REG_30`) **on every
frequency change**. Without it, the PLL remains at the previous calibration and
the receiver becomes desensitized after a shift of only 0.2 MHz (432→432.2:
RSSI 95 instead of 193 even after 0.5 s). With calibration on every step,
the `s` scan catches a generator on the RF frontend; speed is approximately
500–800 steps/s with a 300 µs dwell (previously ~1300 steps/s without calibration,
but the RF frontend was effectively blind).

![RF-filter responses](img/filter_response.png)

![Automatic-filter test](img/filter_auto.png)

## HF/SW Converter (Working on Hardware)


- SW 0.15–18 MHz does not go directly into the BK chip: an external mixer
  (Q14/Q400/Q7/Q708, KDS114) converts it to an IF at `LNAIN` of BK4829 (RX0).
- **Antenna-path supply:** `RF_5VC` (RX0 REG_33 bit4) → Q307 switch →
  `RXV` → UMC4N switches `50RXV`/`30RXV`/`430RXV`… The main antenna (ANT1)
  routes through PIN diodes **D55/D15** (TPM3810F) to LNA Q10, and these open
  only when `RXV` is enabled. Therefore RX0 needs both **`RF_5VC` (bit4) and
  `5R_EN` (bit2)** for SW, not `5R_EN` alone. The 3.5 mm jack (Antenna 2,
  0.153–18 MHz) has no bias and worked even without `RF_5VC`, masking the issue.
  Verified: a −48.5 dBm generator at the antenna base produced RSSI ≈ −88 dBm
  (as in the stock firmware).
- Local oscillator: `LO_IN` = AC output from **PAOUT (pin 17) of U200/BK4819N**
  through C259. Thus **RX1 (BK4819N) in TX/PA mode is the LO**, while
  **RX0 (BK4829) is the AM IF receiver**.
- **IF = `u32MwSwLoFreq`** (not a fixed 30 MHz). The calibration is stored in NOR:
  flash **`0x0A0340`**, u32 in 10 Hz units; stock default `0x0020A760` =
  **21.4 MHz** (stock clamp ≤ `0x989680` = 100 MHz). With high-side injection,
  `LO = f_SW + u32MwSwLoFreq`, and the IF receiver is tuned to `u32MwSwLoFreq`.
- Derived from the stock firmware `ana_ms_ap80_v6.00.03_ff_raw.bin`
  (VA = file+0x8000):
  - `apply/tune` @ `0x13BD0`: for band ≤ 1 (SW/MW and 1.8–18 MHz) —
    `B53A(1, f+Lo)`, `B7FE(1)` (TX), `BA2A(1,0xFF,0x3F)`, `B53A(0, Lo)`,
    `B672(0,2,0)` (BW), `C6C6(0)` (AM registers).
  - `B53A` writes REG_38/39; `B7FE` writes REG_47 `0x6042`, REG_7E `0x303E`,
    REG_36 `0`, REG_52 `0x028F`, REG_37 `0x9D1F`, REG_30 `0xC1FA`;
    `BA2A` = REG_36 `(gain<<8)|0x80|bias`, here `0xFFBF`.
  - Calibration is read at `0x11C9A` from `0x0A0340` (clamped), followed by the
    F600M table from `0x0A0358`.
- `F600M…Start/End/Lo` is a **600 MHz band downconverter**, not SW:
  flash `0x0A0358`, four 16-byte records `{start,end,Lo,0xFFFFFFFF}` (10 Hz):
  `580–630 MHz / LO 450`, `630–680 / 500`, `680–730 / 550`, `730–780 / 570`.
  The stock firmware for band 10 does `B53A(1, Lo)` + TX and
  `B53A(0, f-Lo)` (IF ≈ 130 MHz).
- Firmware status (`radio.c`): `hf_cal_init()` reads the IF from `0x0A0340`;
  `apply_hf()` runs automatically for band ≤ 1:
  - RX0: REG_33 **`0x8014`** (RF_5VC+5R_EN); `tune(IF)` → REG_43 `0x205C`
    (same as stock `B672(chip0, idx=2)`) → `SetModulation(AM)` →
    `SetAGC(false, auto)`. The order matches the stock firmware; without
    `SetAGC(false)` there was overload and whistle.
  - RX1: REG_33 **`0x8014`** (RF_30EN+SW/MW); `tune(f+IF)` and TX registers
    (`REG_30 0xC1FA`, `REG_36 0xFFBF`, `REG_37 0x9D1F`, `REG_52 0x028F`,
    `REG_7E 0x303E`, `REG_47 0x6042`).
  - AM registers match k1-fw and stock `C6C6`: `REG_31|=1`, `REG_42=0x6F5C`,
    `REG_2A=0x7434`, `REG_2B=0x0400`, `REG_2F=0x9990`, `REG_4A=0x54AF`,
    `REG_75=0xF50B`. Thus the key issue was not these registers, but
    AGC/REG_43 and their ordering.
  - When frequency rises above 18 MHz, RX1 returns to RX mode.

## SPI NOR: Settings, Channels, and Band Plan

- Region **0x090000–0x0A0FFF** (68 KiB).
- `0x090000`–~`0x098800`: channels, 64-byte records, name at +0x18 (`CH-016`);
  `LIST1` at `0x096000`.
- **RX band plan**: starts @ `0x099030`, ends @ `0x099068` (u32, 10 Hz):

```
starts: 15300,180000,1800000,3200000,10800000,13600000,17400000,
        35000000,40000000,47000000,58000000,76000000,100000000
ends:   179990,1799990,3199900,7600000,13599990,17399990,34999990,
        39999990,46999990,57999990,75999990,99999990,116000000
```

That is: `0.153–1.8, 1.8–18, 18–32, 32–76, [76–108 gap], 108–136, 136–174,
174–350, 350–400, 400–470, 470–580, 580–760, 760–1000, 1000–1160 MHz`.

- Alternate plan @ `0x0990A0`/`0x0990D8`: 25–32 and 50–60 instead of
  18–32/32–76.
- `0x099000`: u8 band/enable flags. `0x0A0000`, `0x0A8000`: zeros.
  `0x0A0270`: appears to be IQ/ADC calibration.
- `ana_ms_ap80_v6.00.03_ff_publish.bin` appears encrypted/noisy: the band plan
  and constants cannot be extracted from it except through a radio-side dump.

### How to Capture a Dump

- In `src/main.c`: `cal_dump()` = `SpiFlashInfoInit()` +
  `SpiFlashRead(0x090000, 0x11000)`, streamed raw over BUART 115200,
  with `[cal] BEGIN/END` markers.
- Trigger: **hold `*` while powering on**.
- Capture:

```sh
stty -F /dev/ttyUSB0 115200 raw -echo
cat /dev/ttyUSB0 > /tmp/kilo/cal.bin   # wait ~10 s until [cal] END
```

- `SpiFlashRead` works under XIP (driver.a); SDK example —
  `Examples/SpiFlash/SpiFlashExample.c`. Region 0x090000 is not erased by flashing
  (flash.py writes only the code bank).

### NOR Writes and Setting Persistence

- Chip size: **2 MB** (`SpiFlashGetInfo().Capacity = 0x200000`). The last sector,
  `0x1FF000`, contains stock data (not 0xFF), so it is not touched;
  `0x1FE000` was empty (0xFF). `SpiFlashWrite/SpiFlashErase` run from the application
  at runtime: the SDK wrapper calls the ROM routine (`0x007c0411/…15/…19`),
  while application code executes via XIP; no write failures have been measured.
- A/B settings slots: **`0x1FD000`/`0x1FE000`** (4 KiB each). The script searches
  from the top down for a pair of sectors that are both empty (0xFF) or contain
  our block.
  `0x1FC000` — scratch.
- Block: magic/version/size/seq/crc32 + `SaveData` (contrast, BL max/min/time/
  SQL mode, RSSI polling, multiwatch; dwell/confirm/margin/noise/glitch/need;
  both VFOs: frequency/filter/mod/bandwidth/step/gain/squelch; active VFO).
  Torch and `sql_open` are not saved.
- Data is **appended** to the active sector in 64-byte records (header + SaveData),
  without erase; erase (4 KiB) occurs only when the sector fills (~64 records),
  at which point the code switches to the other sector. This reduces save time
  to ~1–2 ms instead of ~50 ms for erase (which caused backlight flicker) and
  reduces flash wear. The previous record remains intact during power loss:
  an interrupted record simply fails CRC. No write occurs if the snapshot matches
  the record already read.
- Delayed save follows k1-fw behavior: a change marks the state dirty and saves
  after 1 s. In scan/TEST/loot/FC/panorama modes, saving is deferred until exit
  (these modes temporarily change `gVfo`). Implementation:
  `src/app/save.c/.h`.
- Console: `flinfo` (capacity, slots, seq), `fltest` (erase+write+read-back in a
  free sector), `cfg` (snapshot), `save` (write immediately).
- Verified on the radio: `fltest PASS`; `g 88`/`v 146.5` → `[nvs] save ok`;
  after restart/reflash, `cfg` shows the saved values and seq increments across
  slots A/B.

## RDA5807M (FM Broadcast)

U202, 87.0–108.0 MHz range, 100 kHz step. I2C uses the keyboard lines:
**SCL = KEY_OUT1 = B9**, **SDA = KEY_OUT2 = B8**, with 10k pull-ups to 3V3.
Registers are 16-bit big-endian, accessed by index at address 0x22 (7-bit 0x11);
reading uses 0x22/0x23 with repeated start.

- The 32.768 kHz crystal is shared with AP8048: XCO → R211 1K → RCLK. RDA runs
  in passive mode, `REG_02 = 0xC001`, and crystal startup takes up to 600 ms.
  The AP8048's own 32k clock is not enabled.
- Init (RDA5807N/M, ID 0x5808): `03=0000, 04=0400, 05=C6AD, 06=6000` (open
  mode), `07=4216`, then `12/13/14/15/16/17/18/1B/1C/1D/25` — register table in
  `src/driver/rda5807.c`.
- Tuning: `CHAN = f10/10000 - 870`, `REG_03 = (CHAN<<6)|0x10`.
  `REG_0A`: STC bit14, ST bit10, READCHAN 9:0.
  `REG_0B`: RSSI 15:9, FM_TRUE bit8, FM_READY bit7.
- Audio LOUT/ROUT is summed through 2K resistors with BK4819 AF_OUT1/2 at `VOL` →
  `VOLSWA` → LN4898. Therefore, when RDA is active, AF for the active BK is muted;
  the second path remains audible if its squelch is open.
- `REG_02 = 0` — power down (crystal stops, outputs high-Z); in this state RDA
  consumes no power and does not interfere with the keyboard.
- Keyboard: OUT2 (SDA) is scanned only while SCL is low; otherwise a START
  condition would appear on the RDA bus.

## Token-Saving Procedures

- **Do not read the PDF end to end.** Text: `pdftotext -layout file.pdf - | rg -n ...`.
  Coordinates/pins/labels: `pdftotext -bbox file.pdf out.html` + a Python parser
  for words by `xMin/yMin` (provides exact net-to-pin mapping).
- **Small schematic labels** — render and crop:
  `pdftoppm -r 600 -png file.pdf out`, then PIL: `crop(box).rotate(±90).resize(2x)`;
  read the image rather than guessing from jumbled text.
- **Stock binary**: first check whether it is encrypted (entropy/noise); if noisy,
  do not waste time disassembling it, obtain the data with a NOR dump.
- **Radio data** — use `SpiFlashRead` + UART dump; do not search for EEPROM/SPI clips.
- Search: `rg -n --glob '!node_modules' --glob '!build' ...`; large files —
  `wc -l` → `rg -n` → `sed -n 'A,Bp'`.
- Diffs/status: `git diff --stat`, `git status --short`, and targeted `rg`.
- Logs — in `/tmp/kilo/*.log`; in replies use `tail`/a summary, not the whole log.
- Before flashing, verify that the radio is in firmware-update mode (power-on with PTT).
