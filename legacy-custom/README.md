# TK11 firmware

Open firmware for the Quansheng TK11: MCU **AP8048** (Cortex-M3, 16 KiB SRAM),
2× **BK4819** (software SPI), **ST7565** display (SPI1, mode 3).

## Build and Flashing

```sh
make
python flash.py -f firmware.bin --pack-stock firmware_v5_publish.bin --stock-version 5.00.01
```

The package contains the address-encrypted application image required by
Bootloader 5.x, inside the stock DES/CRC container. Use
`firmware_v5_publish.bin` with the stock TK11 flasher. For the included serial
updater instead:

```sh
python flash.py -p COM9 -f firmware.bin --raw --ver-char 5
```

The serial updater also converts a plain raw image to the Bootloader 5.x
application format before sending it. Bootloader 6.x and later use a plain
application image.

The AP8048 has 16 KiB SRAM; the linker enforces this limit. The serial bootloader
must be in update mode before using `flash.py`.

## Transmit

On the VFO screen, hold either PTT to transmit FM on the active VFO. PTT keeps
its existing confirm/capture behavior in menus and other apps. `Settings >
Radio > SetTxM` selects DE HAM (28.00–29.70, 144–146, and 430–440 MHz, with a
10 kHz edge guard, plus the 16 PMR446 channel centers), PMR446 (only those 16
12.5 kHz channel centers), Freenet (the eight 12.5 kHz channel centers), or Off.
DE HAM is the default, including for existing saved settings. There is no
all-band unlock. These frequency profiles do not make this radio compliant
with service-specific power, antenna, or equipment requirements. PA bias is set
to its minimum and TX output remains uncalibrated/unverified; use a suitable
dummy load and test equipment before any on-air use.

On the VFO screen, press `#` to show the small `F` function indicator, then
press `5` to open the spectrum analyzer. The analyzer can also be opened with a
long press of `*`.

## Automatic RF-filter Selection

The filter is selected by frequency (`RADIO_ScanFilter`); there is no manual switching.
The boundaries were measured with a tinySA generator (ZS406 Ultra+, FM 1 kHz/3 kHz,
−45 dBm output, 30 dB external attenuator → approximately −75 dBm at the antenna
input, with VCO calibration at every point):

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

\* For HF/SW below 18 MHz, `apply_hf()` overrides the `REG_33` bits.
\** 590–760 MHz is currently a blind spot: the stock firmware uses a 600 MHz
downconverter there (LO 450/500/550/570, IF ~130 MHz), which is not implemented
in this firmware.

### Filter Responses

Loss relative to the best filter at each frequency (0 = best, 35 dB = worst).
The gray area is 590–760 MHz; no filter receives a signal there.

![RF-filter responses](docs/img/filter_response.png)

### Automatic-Filter Test

RSSI with the generator ON and OFF. With a signal, `n=8, g=0`; without a signal,
`n≈55, g≈80`.

![Automatic-filter test](docs/img/filter_auto.png)

Key observations:

- **RX0 (A):** F430 (a wide low-pass filter) outperforms F150 everywhere: F150 is
  22–54 dB worse across the 40–1300 MHz range and 47–54 dB worse at 140–150 MHz.
- **RX1 (B):** F600 for 32–255 MHz; F50 for 255–590 MHz and 900–1150 MHz; F800
  for 760–900 MHz and 1150–1300 MHz. At 100 MHz, F600 wins by 7–24 dB; at
  300–500 MHz, F50 wins by 8–32 dB; at 800 MHz, F800 wins by 6–11 dB.
- Absolute RSSI is not calibrated: `raw/2-160` is accurate at 145 MHz (RX0) and
  approximately 800 MHz (RX1). RX0 reads 5–23 dB high at 100/433/800/1000 MHz,
  while RX1 reads 21–7 dB low at 100/145/433/500 MHz. Relative RSSI is used for
  automatic filter selection.

## Documentation

- `AGENTS.md` — working notes: hardware, pins, build instructions, and known pitfalls.
- `docs/tk11-hardware.md` — register map, HF/SW converter, calibration, and complete
  RF-filter response tables.
