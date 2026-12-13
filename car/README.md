# Moonlight for SYNC 3

![syncmedia playing in Moonlight's window](../docs/images/moonlight-playing.png)

Plays your PC's games on a Ford SYNC 3 screen (QNX 6.5, 800x480), streamed by
[Sunshine](https://github.com/LizardByte/Sunshine). It is a Custom App (QML) and a native service; the
Android app cannot run on SYNC 3, so this uses Moonlight's own protocol library instead.

**First run in a car on 2026-12-12: picture and touch work. Sound, gamepads and the reverse camera are not confirmed yet.** [STATUS.md](STATUS.md) says what was tested and what was not. To install it, see [docs/INSTALL.md](../docs/INSTALL.md).

## Needs

- FMods Tools 3.5 and Custom Apps Loader on SYNC 3, and a FAT32 USB drive
- Sunshine on the PC
- The car online: home Wi-Fi, or a phone's hotspot
- A USB gamepad (Xbox 360, Xbox One/Series, DualShock 4, DualSense, Switch Pro, most others), or your
  finger as the mouse. There are no gamepad buttons on the screen.

Gamepad Support v1.0 from SyncDB is optional: it only changes Ford's "unsupported USB device" message.

## Build and test

In Linux or WSL with Docker, GCC, Python 3, Qt 5.15 (`qmltestrunner`), FFmpeg's libraries and the image `qnx65-armv7-toolchain:8.5`
from [luka-dev/qnx65-armv7-toolchain](https://github.com/luka-dev/qnx65-armv7-toolchain), whose own page explains what the QNX SDK
part requires of you. `ML_QNX_IMAGE` names another image. The folders are `DL` (default `/work/dl`) for library sources and `OUT`
(default `/work/build/...`) for results.

```
tools/fetch.sh                # library sources, once
tools/pack.sh                 # builds for the car, makes dist/
tests/unit.sh                 # pieces, with address and undefined-behaviour checks
tests/e2e.sh                  # streams from a real Sunshine
python3 tests/usb.py          # gamepads being pulled out, busy, stalled
tests/app.sh                  # every page, pictures in /tmp/ml-shots
tests/app-real.sh             # the app with the real service
tests/installer.sh            # install, update, uninstall, crashes, on a pretend car
tests/qnx/run.sh              # the car's program on a real QNX 6.5 kernel in QEMU
```

`tests/qnx/run.sh` also needs a checkout of the toolchain in `TC` (default `/work/tc`). `tests/e2e.sh` needs an installed Sunshine.

The car program contains no QNX library. `USB=static tools/pack.sh` links the SDK's `libusbdi.a` in, for a car without its own copy:
keep such a build to yourself, because that library may not be passed on.

## Switching it off

- A file named `Moonlight-disable` at the root of any inserted USB drive stops the service.
- The uninstall drive removes everything, including the pairing.

## How it fits together

`app/` asks `src/` (a service on `127.0.0.1:47811`) for its state twice a second. The service pairs,
streams, decodes with the car's hardware decoder, draws its own window, plays sound and reads gamepads.
The window exists only while the app is open and answering, and stays smaller than the screen until you
have checked that the reverse camera comes up over a full-screen video.
