# syncmedia

![syncmedia's home screen](../docs/images/syncmedia-dusk.jpg)

A full-screen home for Stremio (or [an app of your own](../docs/YOUR-OWN-APP.md)), Steam and YouTube without ads. Made for a couch, a controller and, through
Sunshine and Moonlight, a car's 800x480 screen.

| | Controller | Touch or mouse | Keyboard |
|---|---|---|---|
| Choose | Stick or D-pad | Slide the bubble, or point | Arrows |
| Open | A | Tap | Enter |
| Settings | Start | Button at the top right | Up, Enter |
| Back to syncmedia | Hold View (Share) for a second | Point at the grip on the right edge, or tap it, then tap the house | Ctrl+Alt+Home |

The grip shows for a few seconds after a touch. Over a game it stays hidden until the pointer is at the edge; going home leaves the game running.

Through Moonlight a finger arrives as a mouse. Over Stremio, Steam's Big Picture and YouTube, syncmedia makes a touch
of it again (`electron/finger.js` decides, `electron/fingers.js` talks to Windows), so pages scroll and coast as on a
tablet. The PC's own mouse is left alone. The pointer at the middle of the right edge brings out the house over any app,
games included. Tapping a text field in Stremio brings up a keyboard; its button is also under the house. YouTube and Steam have their own.

YouTube's TV page has no way back without a remote control. syncmedia adds two buttons at the top right: Back, and Home for
YouTube's first page. Over a video they show after a touch and while it is paused; a gamepad or a keyboard hides them.

The app's folder, its program file and its data are still called `Salon`, its first name.

To install it, see [docs/INSTALL.md](../docs/INSTALL.md).

## In Sunshine

Run `sunshine/add-to-moonlight.ps1` (`-Remove` takes it out again; it restarts Sunshine). Or by hand, in
Sunshine's page, Applications, Add new:

- Application name: `syncmedia`
- Command: `"C:\Users\<you>\AppData\Local\Programs\Salon\Salon.exe"`
- Image: `C:\Users\<you>\AppData\Local\Programs\Salon\resources\app.asar.unpacked\build\cover.png`

## In Stremio, once

Settings: turn on gamepad support, and "Pause when minimized" so that a film stops when you go home.

## Good to know

- YouTube is its own TV interface with the ads taken out of what it receives. When YouTube changes that, ads may
  come back until `vendor/vacuumtube` is updated.
- Some videos arrive copy-protected and do not play, rented films among them.
- Your YouTube sign-in stays in Salon's own data folder (`%APPDATA%\Salon`).

## Building

Node 22 or newer. `npm ci`, `npm start`, `npm run dist`. Build from a short folder path: the installer tool
fails beyond 260 characters.

The tests run syncmedia beyond the screen's edge, where it opens no other program: `node tests/<name>.mjs` after `npx vite build`.
`packaged.mjs` tests the packed app named in `SALON_EXE`. `live.mjs`, `live2.mjs`, `live3.mjs`, `real.mjs` and `scroll.mjs` use the real
screen, the real programs or both: run them only when nobody is using the PC.

## Made with

[VacuumTube](https://github.com/shy1132/VacuumTube), [Liquid Glass UI](https://github.com/bilalgursen/liquid-glass), Electron and React.
All parts, pictures and licences: [THIRD_PARTY.md](THIRD_PARTY.md).
