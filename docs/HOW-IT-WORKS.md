# How it works

```
 Windows PC                                                  Ford SYNC 3 (QNX 6.5, ARMv7)
 ┌──────────────────────────────┐                            ┌─────────────────────────────────┐
 │ syncmedia                    │   picture, sound (UDP)     │ moonlight (native service)      │
 │  Stremio / your app          │ ─────────────────────────► │  decodes with the car's chip    │
 │  Steam Big Picture           │                            │  draws in its own window        │
 │  YouTube TV page, no ads     │   touch, keys, gamepad     │            ▲ 127.0.0.1:47811    │
 │            ▲                 │ ◄───────────────────────── │            ▼                    │
 │ Sunshine: captures, encodes  │      Wi-Fi or hotspot      │ Main.qml in Custom Apps         │
 └──────────────────────────────┘                            └─────────────────────────────────┘
```

## Why these choices

**The PC does the work.** SYNC 3 is a small computer with no app store and no Android. Instead of porting Stremio and YouTube to it, the car only plays a video stream and sends touches. Anything that runs on the PC then runs in the car.

**Moonlight's protocol, not its app.** Moonlight's Android and PC apps cannot run on QNX. Its protocol library, `moonlight-common-c`, is plain C and can. The service links that library and adds what SYNC needs: pairing, the car's decoder, a window, sound and USB gamepads.

**Two halves in the car.** A QML page is the easy way to get buttons on SYNC, but it cannot decode this video. The service does that. They talk over HTTP inside the car, and the page asks for the state twice a second. If the page goes away, the service takes the picture off the screen.

**syncmedia, because a desktop is too small at 800x480.** It is an Electron window with three large tiles. It opens Stremio and Steam as they are, finds their window, makes it full screen, and puts a small grip on the right edge that always leads back.

**YouTube's TV page.** It is made for large screens and few buttons. [VacuumTube](https://github.com/shy1132/VacuumTube)'s patches take the ads out of what it receives. It expects a remote control, so `pc/electron/youtube-buttons.js` adds Back and Home.

**A finger is more than a mouse.** Moonlight sends a finger as a mouse, and the network bunches its moves. `pc/electron/finger.js` makes a real touch of it again, evenly spaced, so that lists scroll and coast. Taps stay clicks, and the PC's own mouse is left alone.

## What the car taught us

- **SYNC's screen cuts a picture that is larger than its window.** It does not shrink it. The PC must send exactly the window's size: 680x408 in the window, 800x480 in full screen.
- **QNX's `df` prints no heading without `-P`.** A script that skips the first line then reads nothing. Our first install stopped there.
- **Compare copies instead of asking for free space.** The installer compares each file after copying it, and only then swaps the folder in.
- **More pictures a second is not always better.** In an earlier project on the same car, 60 starved Ford's own interface. 30 is the default.
- **The decoder, screen, sound and USB libraries are looked up while running** (`dlopen`). A car with a different library then gives a readable message and not a program that will not start. For USB there is a second reason: QNX's copy may not be passed on.
- **Everything of Ford's that is borrowed goes back**, also after a crash: `car/packaging/boot.sh` returns the sound source when the service ends for any reason.
- **The reverse camera must win.** Nobody can promise that for every car, so full screen stays locked until the owner has seen it work.

## What the PC taught us

- **Sunshine counts everything an app starts as part of it.** Stremio, started by syncmedia, kept a closed syncmedia "open", and Moonlight then showed only the desktop. Explorer starts the programs now, and syncmedia reads Sunshine's log to come to the front when somebody connects.
- **YouTube's TV page presses whatever has the focus when a pointer lands anywhere.** Our buttons must hear a touch first and keep it to themselves.

## Files

| | |
|---|---|
| `car/src/host.c`, `httpc.c`, `identity.c`, `pair_crypto.c` | Finding, pairing with and asking Sunshine |
| `car/src/stream.c`, `video.c`, `audio.c` | The stream, the decoder and the window, the sound |
| `car/src/pad.c`, `pad_usb.c` | Gamepads |
| `car/src/server.c`, `car/app/` | The page and what it asks |
| `car/packaging/` | The installer and the start script |
| `pc/electron/main.js`, `apps.js` | The window, the grip, opening and leaving apps |
| `pc/electron/youtube.js`, `pc/vendor/vacuumtube/` | YouTube |
| `pc/electron/finger.js`, `fingers.js` | Touch |
| `pc/src/` | The home screen |
