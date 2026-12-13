# Use your own app instead of Stremio

syncmedia's home screen has three places. Steam and YouTube keep theirs; the first one can be any Windows program: Kodi, Plex, Jellyfin, VLC, an emulator.

1. Close syncmedia: its settings (top right) > **Close syncmedia**.
2. In a PowerShell window in this repository's `pc` folder:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\tools\use-app.ps1 -Name "Kodi" -Path "C:\Program Files\Kodi\kodi.exe" -NoF11
   ```
3. Open syncmedia. The first tile has the new name and the program's icon.

| | |
|---|---|
| `-Name` | What the tile says |
| `-Path` | The program's `.exe`, or a shortcut (`.lnk`) |
| `-NoF11` | Add it when the program opens full screen by itself, or when F11 does something else in it. Without it, syncmedia presses F11 until the program fills the screen. |
| `-Process` | Only when the window belongs to another program than `-Path`, as with a shortcut or a launcher: `-Process msedge.exe` |
| `-Icon` | Your own `.png` or `.jpg` for the tile |

Back to Stremio:

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\use-app.ps1 -Stremio
```

**Does it fit?** It should open a normal window, work full screen and have buttons big enough for a finger: the car's screen has 800x480 pixels. Your app gets what Stremio gets: fingers that scroll, a keyboard under the house on the right edge, and minimizing when you go home. syncmedia does not pause it, so look for "pause when minimized" in its settings.

**A web page as an app**: in Edge, open the page, then **… > More tools > Apps > Install this site as an app**. Use the shortcut it makes with `-Process msedge.exe`. Films from services with copy protection usually stream as a black picture; nothing here works around that.

**More than one app, or another place**: that is a change to the code, which an AI can make for you. Point it to `pc/electron/apps.js` (how an app is opened and found) and `APPS` in `pc/src/main.jsx` (the tiles).
