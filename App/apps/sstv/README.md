# SSTV

This experimental overlay app transmits the radio's boot logo and decodes
monochrome SSTV pictures from received FM audio. It supports Robot 36/72,
Martin M1/M2, Scottie S1/S2/DX, and PD50/90/120/160/180/240/290. The receiver
detects the mode from the VIS header, samples PA4 audio at 9.6 kHz, and draws
images progressively. Colour is not decoded; received and transmitted images
are grayscale.

TX uses the firmware's FM app-transmit services and permission checks, on the
selected TX VFO, at the lowest calibrated power (LOW1). It observes the
firmware's calibrated-band, lock, modulation and battery guards. The app also
enforces a 300-second hard limit because the firmware's normal `TxTOut` does
not cut off overlay-app transmissions. This allows the longest listed modes
to finish, with EXIT available to abort at a sync boundary.

Use an appropriate antenna and legal frequency. Long transmissions can heat
the radio; allow it to cool between tests. SSTV TX has not yet been verified
on physical TK11 hardware.

## Use

1. Tune to an SSTV signal in FM. For ARISS events, use the announced frequency
   and account for Doppler.
2. Open **SSTV** from the Apps menu. The app starts listening immediately.
3. Use **MENU** to send the boot logo in the selected SSTV mode. Press **1**
   to cycle TX modes; **F**, then **1** cycles backward. **EXIT** aborts TX.
4. During reception, use **2** to switch threshold/dither rendering, **3** to
   toggle the speaker, and **4** to view the last image or return to the info
   screen. **EXIT** returns from reception or the image view, then exits.

PTT never starts SSTV transmission. A denied TX request reports `TX denied`;
the app does not bypass the firmware's band, battery, lock or FM-only checks.

The last screen is retained when the app exits. A new picture replaces it.
Receive level, squelch, and timing can affect decoding; test with a strong,
clean FM signal first.

## Build

```sh
./compile-app.sh sstv
```

The package is written to `build/Apps/SSTV.app`. The source includes the
receiver model and emulator test under `test/`. The app requires API level 4
for TX power control in addition to the API level 3 audio-capture services.
