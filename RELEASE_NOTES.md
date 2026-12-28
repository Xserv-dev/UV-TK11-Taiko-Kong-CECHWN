# Release notes

## Current development snapshot

This snapshot packages the CECHWN-style TK11 firmware target as a standalone
buildable source folder.

### Added and updated

- Added the CECHWN-inspired VFO and menu presentation while retaining the
  TK11-native drivers and receiver behavior.
- Replaced the VFO A/B text labels with a right-pointing marker on the active
  VFO. Each VFO row displays its selected filter as F1-F7; RF_800 at 1 GHz and
  above is labeled F7+.
- Added the `#`, then `*` shortcut to open the TK11-native Apps menu.
- Added VFO W/N selection (7 kHz narrow or 12 kHz wide), selectable battery
  text (Percent/Voltage/None), and power-on messages (Voltage/Logo/None/All).
- POnMsg can now be edited by pressing `MENU` once and using the `LEFT` and
  `RIGHT` arrow keys to lower or raise the selection.
- Added POnMsg as item 12 in the active VFO settings menu.
- Added SetFnt as item 13, with 14 distinct digit/text style combinations
  affecting the large frequency display and small text throughout the UI.
  The font selection is stored in unused bits of the existing active-VFO
  setting byte, preserving the 48-byte SaveData layout and prior records.
- Added per-VFO RxDCS, RxCTCS, TxDCS, and TxCTCS settings, with 50 CTCSS tones
  and 104 normal plus 104 inverted DCS codes. CSS selections persist with the
  existing VFO settings.
- Included built-in spectrum analysis, HF scan, multi-band scan, panorama,
  frequency counter, findings list, and receive-only SSTV/APRS tools.
- Added hold-to-transmit PTT1/PTT2 for FM on the active VFO, restricted to the
  German handheld amateur bands selected for this build; 50 MHz and all
  out-of-whitelist frequencies are blocked.
- Added an emulator-only build option for receive-audio injection from WAV
  files; the default physical-radio build keeps its AP8048 ADC capture path.
- Added standalone Windows and POSIX build scripts; generated build files and
  the firmware image remain inside this folder's `build/` directory.

### Receive features

- SSTV receive detects Robot 36/72, Martin M1/M2, and Scottie S1/S2/DX.
- APRS receive displays the latest four valid AX.25 UI frames.
- The simulator can provide 48 kHz virtual ADC samples from 16-bit PCM WAV
  files and play them through browser speakers when the firmware opens audio.

### Limitations

- SSTV and APRS transmission are not implemented.
- Emulator-audio firmware images are virtual-only and must not be flashed to
  a physical TK11.
- Decoder audio routing requires validation on physical TK11 hardware.
- DCS/CTCSS RX code squelch and TX tone generation have not yet been validated
  on TK11 hardware. TX offset, microphone gain/bar, and Roger/MDC/CB are not
  implemented. Actual TX power and RF behavior remain unverified on hardware;
  validate with suitable RF test equipment before on-air use.
- SI4735-dependent HF features are unavailable on the TK11 hardware.
- F4HWN `.app` overlays and multiboot are disabled because their runtime and
  flash layout have not been validated against TK11.

For build requirements and commands, see [README.md](README.md).
