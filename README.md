# CECHWN firmware for Quansheng TK11

CECHWN is a TK11-focused firmware build for the AP8048 MCU. This repository
contains the firmware, overlay-app sources, build tooling and TK11-specific
documentation.

**Release: 1.3.0 — experimental.** Bootloaders 4.x–8.x are targeted. Earlier
TK11 firmware builds were tried on one 5.x radio and one 6.x radio; this
release has not yet been verified on hardware. Back up the original firmware
and radio calibration before updating.

## Release notes

- The firmware identity and on-radio information now show **CECHWN v1.3.0**.
- The flash map follows layout 2 for UV Studio app and slot management.
- APRS profile and transmit settings are held in RAM under layout 2. They
  return to their defaults after a radio restart.

## What is TK11-specific

- **One receiver, two displayed VFOs.** The TK11 alternates its receiver
  between VFO A and B; the two-line screen does not mean both receive at once.
- **Two physical PTT buttons.** PTT1 addresses VFO A and PTT2 addresses VFO B.
- **Radio controls and display.** The home screen shows both VFOs, signal
  information and a CECHWN title bar. Font 14 is available in the display
  settings.
- **Multiboot and configurations.** Three firmware slots and three separate
  configuration banks are supported.
- **Overlay apps.** The app pool supports tools and radio apps including APRS,
  Spectrum, Broadcast FM, RF Log, System Info, experimental RTTY, and
  experimental SSTV TX/RX.
- **Frequency coverage.** The interface allows tuning from 0.15 to 1300 MHz.
  Performance depends on the radio's filters and conversion paths.
- **Modulation.** FM is the only transmit mode. AM, USB and the experimental
  LSB mode are receive-only; LSB has not yet been verified on hardware.

For app key bindings and individual app behavior, see the README files under
[`App/apps/`](App/apps/). TK11 hardware and calibration details are in
[`tk11/docs/`](tk11/docs/).

## Limits and safety

- FM transmission is enabled only in the calibrated ranges **136–174 MHz**
  and **400–470 MHz**; each upper bound is excluded. Calibration and local
  regulations still apply.
- Only one receiver is active at a time. Dual Watch and Full Watch switch
  between listening tasks; they are not simultaneous dual reception.
- Bootloader support is not equally verified across versions. Only 5.x and
  6.x hardware have been tried so far.
- UV Studio may clear data from incompatible older layouts while preparing
  slots or apps. Keep a backup before using it.

Do not transmit without a suitable antenna and a legal operating frequency.
This firmware is provided as-is; an interrupted update can leave the radio
unable to start.

## Build

The standard build uses the `CECHWN` CMake preset. With Docker and Bash:

```sh
./compile-firmware.sh CECHWN
```

Or build natively with CMake, Ninja and the Arm GNU Toolchain:

```sh
cmake --preset CECHWN
cmake --build --preset CECHWN --parallel 4
```

The firmware image is
[`build/CECHWN/tk11-cechwn.bin`](build/CECHWN/tk11-cechwn.bin). Companion
outputs are `tk11-cechwn.elf`, `tk11-cechwn.hex` and `tk11-cechwn.map` in the
same directory. The image must fit the
188 KiB firmware slot; the linker also enforces the 32 KiB RAM budget.

Overlay apps can be built separately:

```sh
./compile-app.sh                 # all apps
./compile-app.sh aprs spectrum   # selected apps
```

The resulting `.app` files are written to `build/Apps/`.

## Updating the radio

Use the **TK11** firmware image in [UV Studio](https://armel.github.io/uvstudio/#flash).
Do not select a UV-K1 or UV-K10 Pro image. Back up calibration first, keep the
radio powered throughout the update, and follow UV Studio's on-screen process.

For CHIRP, use the dedicated
[`f4hwn.chirp.tk11.v8.0.0.py` module](https://github.com/armel/uv-tk11-firmware-custom/releases/tag/v8.0.0).
The UV-K1 module can identify the radio but may offer incompatible settings.

## Flash layout 2

The TK11 shares its 2 MiB NOR flash between the bootloader, firmware, radio
settings and apps. These ranges are useful when inspecting the layout:

| Address range | Purpose |
| --- | --- |
| `0x008000–0x036FFF` | Running firmware |
| `0x0B0000–0x0B0FFF` | Settings directory |
| `0x0B1000–0x0B2FFF` | Firmware calibration data and logo |
| `0x0BD000–0x0BEFFF` | APRS receive log |
| `0x0C0000–0x0C4FFF` | Free region in layout 2 |
| `0x0C9000–0x158FFF` | Three 192 KiB firmware slots |
| `0x159000–0x179FFF` | Three configuration banks |
| `0x17A000–0x1FAFFF` | 129-page overlay-app pool |

The [layout definition](App/driver/flash_layout.h) is authoritative. The
[Flash Map app](App/apps/flashmap/) provides an on-radio view of the flash.
APRS profile settings are not stored in `0x0C0000–0x0C1FFF` in this layout.

## Project background and credits

CECHWN is maintained here as a TK11-specific configuration and hardware port.
It builds on the open-source UV-K1/UV-K5 V3 work by Muzkr and Armel, F4HWN's
UV-K5 firmware, Egzumer's work, and the original UV-K5 firmware by DualTachyon.
See the linked projects for their respective histories and contributions:

- [F4HWN UV-K1 / UV-K5 V3 firmware](https://github.com/armel/uv-k1-k5v3-firmware-custom)
- [F4HWN UV-K5 firmware](https://github.com/armel/uv-k5-firmware-custom)
- [Egzumer UV-K5 firmware](https://github.com/egzumer/uv-k5-firmware-custom)
- [Original UV-K5 firmware](https://github.com/DualTachyon/uv-k5-firmware)
- [TK11 hardware research](https://github.com/armel/tk11-teardown)

The repository is distributed under the [Apache License 2.0](LICENSE); see
[`NOTICE`](NOTICE) for third-party notices. MVSilicon's redistribution terms
for `Drivers/AP8048_Driver/driver.a` have not been confirmed. Resolve that
before publishing a firmware image containing the library.
