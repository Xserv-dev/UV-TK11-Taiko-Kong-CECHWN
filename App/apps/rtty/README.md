# RTTY

RTTY is an experimental overlay app for 22.73-baud ITA2/Baudot text. The
TK11 and F4HWN UV-K5 V3 packages use separate receive adapters.

## Radio path and limits

The app does not use the BK4819/BK4829 packet-FSK FIFO. It uses FM AFSK with
1275-Hz mark and 1445-Hz space tones. This is a 170-Hz audio-tone shift, not
direct 170-Hz RF carrier-shift FSK. Both radios must use this custom audio
pair and 22.73-baud timing. TX goes through the firmware's existing FM
transmit services and guards.

The TK11 package classifies tones using the BK4829's AF frequency counter.
The V3 package samples the FM-demodulated audio on PA4 at 9.6 kHz and uses
software tone discrimination, avoiding the BK4819's undocumented `REG_6E`.
Both receive paths are experimental and have not been tested on-air.

Transmission is started only with MENU and goes through the firmware's
existing app TX permission checks, calibrated bands and power, battery guard,
and FM-only guard. Do not transmit except where permitted by local rules.

## Controls

### Receive

| Key | Action |
| --- | --- |
| `1` | Open the message editor |
| `MENU` | Send the current draft |
| `0` | Clear the displayed received text |
| `EXIT` | Close RTTY |

### Edit

| Key | Action |
| --- | --- |
| `2`-`9` | Multi-tap letters |
| `0` | Insert a space |
| `1` | Multi-tap punctuation |
| `*` | Toggle between letters/punctuation and direct digits |
| `UP` / `DOWN` | Move the cursor |
| `F` | Delete before the cursor |
| `MENU` | Send the draft |
| `EXIT` | Return to receive |

Hold EXIT during transmission to abort at a character boundary. PTT does not
start a transmission.

Build the TK11 package with `./compile-app.sh rtty` (`RTTY.app`). For the
F4HWN UV-K5 V3 Fusion firmware, build with
`RTTY_TARGET=UVK5V3 ./compile-app.sh rtty`; this produces
`build/Apps/RTTYV3.app`. The V3 target requires the overlay-app platform and
API level 3 or newer. Launch either package from the overlay app menu; neither
reserves a dedicated shortcut.
