# Status

Version 0.1.4, December 2026. One car so far: a 2016 Ford Edge, SYNC 3.4.23188, 8-inch screen, FMods Tools 3.5.

## Seen in the car

| Date | Version | Seen | Cause, fix |
|---|---|---|---|
| 2026-12-12 | 0.1.0 | FMods' install screen opened and stopped at 5 %: "Free space unknown". Nothing was installed or changed | QNX's `df` prints no heading without `-P`, and the script skipped the only line. 0.1.1 compares every copied file instead |
| 2026-12-12 | 0.1.1 | Installed, with a pairing made on the PC. syncmedia streamed in the small window, touch worked, 66-88 ms shown, 30 pictures a second. The right and bottom of the picture were cut off | The car's screen cuts a picture larger than its window. 0.1.2 asks the PC for the window's exact size |
| 2026-12-12 | 0.1.2 | The whole picture, centred, in the small window. 200 ms or more at times, and short "Weak connection" messages. | |

**Not confirmed in a car yet:** pairing with the four digits from the car's page, sound, full screen, the reverse camera over the video, gamepads, and versions 0.1.3 and 0.1.4.

- 0.1.3 offers the reverse-camera check, and with it full screen, before the first game.
- 0.1.4 looks up QNX's USB library in the car instead of containing a copy. If the car has none, gamepads do not work and everything else does.

## Checked on a PC

| What | How |
|---|---|
| Pairing, game list, play, resume, quit, lost and returning PC, 3 % packet loss | `tests/e2e.sh`, against a real Sunshine, with memory checks |
| Picture, sound, touch, keys, gamepad | The same, with stand-ins for the car's decoder, screen, sound and USB libraries |
| Gamepad reports, damaged input, encryption, packet repair | `tests/unit.sh` |
| Gamepads busy, stalled, pulled out | `tests/usb.py` |
| Every page of the app | `tests/app.sh` and `tests/app-real.sh`, Qt 5.15 |
| Install, update, interruption, damaged drive, uninstall, off switch | `tests/installer.sh`, with dash and QNX's ksh |
| The car's own program | `tests/qnx/run.sh`, on a real QNX 6.5 kernel in QEMU |

## Questions only a car can answer

1. Is the sound heard through FMods' virtual source, and how late?
2. Does the reverse camera come up over a full-screen video?
3. Does the car have `libusbdi.so.2`, and does it hand us the gamepad beside FMods' own gamepad tools? The app's report says `pad_usb=listening`, `unavailable` or `no_library`.
4. How many pictures a second can it copy at 800x480?

## Known limits

- No gamepad buttons on the screen. Touch is a mouse.
- No microphone, no HDR, no surround sound. The picture is 800x480 in full screen, 680x408 otherwise.
- The Xbox 360 wireless receiver and the Xbox Wireless Adapter do not work: use a cable.
- Laid out for the 8-inch 800x480 screen.
- Some hotspots block UDP, and then no picture arrives.
