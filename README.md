# CECHWN-style firmware port for Quansheng TK11

This standalone firmware target adapts the CECHWN interface and selected tools
to the Quansheng TK11, using the user-provided Fagci `tk11-fw-main` source as
its hardware base. TK11 startup, radio, display, keypad, and linker support are
retained; the UV-K1/UV-K5 V3 target elsewhere in the repository is separate.

For a quick project overview, open the [presentation page](presentation.html)
or copy the ready-to-post [GitHub Show & Tell description](SHOW_AND_TELL.md).
The presentation is a single-screen landscape layout with a portrait phone
illustration, clearly labeled as a concept rather than a hardware screenshot.

## Features

- Two-row VFO display, compact 3x5 status-bar text, CECHWN-inspired menus, and
  TK11-native receiver controls.
- Active-VFO triangle and per-VFO filter labels F1-F7; F7+ is shown for the
  RF_800 filter at frequencies of 1 GHz and above.
- Settings include LCD inversion, list-style menus, battery text modes
  (Percent/Voltage/None), power-on messages (Voltage/Logo/None/All), and 14
  SetFnt styles. SetFnt changes both the large frequency digits and all small
  UI text, using standalone copies of the F4HWN font tables.
- The VFO settings offer a W/N shortcut for 7 kHz narrow and 12 kHz wide
  bandwidth, plus per-VFO RxDCS, RxCTCS, TxDCS, and TxCTCS selections. CTCSS
  provides 50 tones; DCS provides 104 normal and 104 inverted codes.
- The VFO Apps menu launches TK11-native spectrum analysis, HF scan,
  multi-band scan, panorama, frequency counter, findings list, SSTV receive,
  and APRS receive.
- Receive-only SSTV supports Robot 36/72, Martin M1/M2, and Scottie S1/S2/DX.
  APRS displays the latest four valid AX.25 UI frames.
- PTT1 and PTT2 key the active FM VFO only while held. This build restricts TX
  to 28-29.7 MHz (5 W hardware ceiling), 144-146 MHz (10 W), and 430-440 MHz
  (10 W), with a 10 kHz edge guard; it blocks 50 MHz and all other frequencies.

## Controls

- On the VFO screen, press `#` to arm the function key (`F` appears before
  `CECHWN`), then press `*` to open the Apps menu.
- Press `MENU` briefly to open the active VFO settings and long-hold `MENU`
  for general settings.
- In the active VFO settings menu, `POnMsg` is item 12. Press `MENU` once,
  then use `LEFT` to lower or `RIGHT` to raise the choice (`None`, `Logo`,
  `Voltage`, or `All`); press `MENU` again when finished. The choice is saved
  with the other settings.
- `SetFnt` is item 13 immediately after `POnMsg`. Use `LEFT`/`RIGHT` to choose
  among Terminus, Alternate, 7-Segment, Original, small-caps and block
  combinations, Minecraft, or Font 14. The selection applies across the UI
  and is saved without changing the existing saved-record size.
- The VFO screen's receiver-selection key switches the active receiver/VFO.

## Build

The project files and firmware dependencies are included here: CMake
configuration, ARM toolchain file, linker scripts, CMSIS headers, native
drivers, and the required driver library. Install CMake 3.22 or newer, Ninja,
and the GNU Arm Embedded Toolchain (`arm-none-eabi-gcc`,
`arm-none-eabi-objcopy`, and `arm-none-eabi-size`) and add them to `PATH`.

From this directory, run the script for your platform:

```powershell
.\buildfirmware.bat
```

```sh
sh ./buildfirmware.sh
```

Or build manually:

```sh
cmake -S . -B build -G Ninja
cmake --build build
```

Generated CMake files and build outputs stay in `build/`. The firmware image is
`build/tk11-cechwn.bin`. It is a build artifact, not a flashing utility; use a
TK11-compatible flashing method and verify the image before flashing hardware.

### Emulator-audio firmware

The simulator can feed 16-bit PCM WAV audio to the receive decoders using a
virtual 48 kHz ADC mailbox. Build a separate emulator-only image:

```sh
cmake -S . -B build-emu -G Ninja -DTK11_EMULATOR_AUDIO=ON
cmake --build build-emu
```

Load `build-emu/tk11-cechwn.bin` into `tools/tk11-simulator`. This build
replaces the physical ADC capture path with an emulator mailbox and must not
be flashed to a radio. The default build retains the hardware ADC path.

## Known limitations

- SSTV and APRS are receive-only; neither has a transmission path.
- The emulator-audio firmware option is only for virtual RX audio and does not
  add a TX audio path.
- FM1/FM2-to-VFO audio routing for the decoders still needs validation on a
  physical TK11.
- TX offset, microphone gain/bar, and Roger/MDC/CB settings are not
  implemented. DCS/CTCSS TX generation and RX code-squelch behavior still
  need validation on TK11 hardware; transmitter output power also needs RF
  test equipment, since hardware power ratings are ceilings, not calibration.
- SI4735-only HF modes are not available because the TK11 uses different
  hardware.
- External F4HWN `.app` overlays, their installation, and F4HWN multiboot are
  disabled. Their runtime ABI and flash layout have not been validated for
  TK11 and overlap with TK11 data storage.

See [Release notes](RELEASE_NOTES.md) for the current snapshot summary and
[`docs/tk11-hardware.md`](docs/tk11-hardware.md) for hardware notes. The
provided source archive did not include a project-wide license; original
source headers and the vendored printf license are preserved.
