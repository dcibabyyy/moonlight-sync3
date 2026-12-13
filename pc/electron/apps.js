// Stremio and Steam are their own programs: open them full screen, notice when they are gone.
// `app` in the settings puts a program of your own in Stremio's place (tools/use-app.ps1 writes it):
//   name        what its tile says
//   path        the .exe, or a shortcut (.lnk)
//   process     the program its window belongs to, when that is not the .exe above
//   fullscreen  false: it fills the screen by itself, F11 is never pressed in it
//   icon        a picture for the tile; without one, the program's own small icon
const { app: electron, shell, nativeImage } = require('electron')
const { spawn, execFileSync } = require('child_process')
const fs = require('fs')
const path = require('path')
const win = require('./win32')
const settings = require('./settings')

const wait = (ms) => new Promise((done) => setTimeout(done, ms))

function registry(key, name) {
  try {
    const text = execFileSync('reg', ['query', key, ...(name ? ['/v', name] : ['/ve'])], { encoding: 'utf8', windowsHide: true, stdio: ['ignore', 'pipe', 'ignore'] })
    return /REG_\w+\s+(.+?)\s*$/m.exec(text)?.[1] ?? ''
  } catch {
    return ''
  }
}

const fromCommand = (command) => /"([^"]+\.exe)"/i.exec(command)?.[1] ?? ''
const firstThatExists = (...files) => files.find((file) => file && fs.existsSync(file)) ?? ''

const stremioPath = () => firstThatExists(
  fromCommand(registry('HKCR\\stremio\\shell\\open\\command')),
  path.join(process.env.LOCALAPPDATA ?? '', 'Programs', 'Stremio', 'stremio-shell-ng.exe'),
)
const steamPath = () => firstThatExists(
  registry('HKCU\\Software\\Valve\\Steam', 'SteamExe').replace(/\//g, '\\'),
  fromCommand(registry('HKCR\\steam\\shell\\open\\command')),
)

// Explorer starts it, not syncmedia: Sunshine counts whatever syncmedia starts as part of it. With Stremio left
// behind, it took a closed syncmedia for an open one, and Moonlight only ever showed the desktop.
const outside = (target) => spawn('explorer.exe', [target], { detached: true, stdio: 'ignore' }).unref()

const chosen = settings.get().app
const own = chosen && typeof chosen.path === 'string' && chosen.path ? chosen : null
const ownProgram = own && (own.process || path.win32.basename(own.path)).toLowerCase()

// `keys`: it has no keyboard of its own, so the house offers one. `f11`: that key fills the screen.
const apps = {
  stremio: {
    keys: true,
    f11: true,
    installed: () => !!stremioPath(),
    start: () => outside(stremioPath()),
    find: () => win.findWindow((program, title) => /^stremio(-shell-ng)?\.exe$/.test(program) && title !== ''),
    programs: /^stremio/,
    patience: 25000,
    leave: (hwnd) => win.minimize(hwnd),
  },
  ...(own && {
    own: {
      keys: true,
      f11: own.fullscreen !== false,
      installed: () => fs.existsSync(own.path),
      start: () => outside(own.path),
      find: () => win.findWindow((program, title) => program === ownProgram && title !== ''),
      programs: { test: (program) => program === ownProgram },
      patience: 40000,
      leave: (hwnd) => win.minimize(hwnd),
    },
  }),
  steam: {
    installed: () => !!steamPath(),
    start: () => outside('steam://open/bigpicture'),
    find: () => win.findWindow((program, title) => program === 'steamwebhelper.exe' && /big picture|steam/i.test(title) && title !== ''),
    programs: /^(steam|steamwebhelper)\.exe$/,
    patience: 60000,                // Steam may have to update itself first.
    leave: () => shell.openExternal('steam://close/bigpicture'),
    // Leaving Big Picture brings up Steam's ordinary window, which nobody asked for.
    tidy: () => {
      const hwnd = win.findWindow((program, title) => program === 'steamwebhelper.exe' && title === 'Steam')
      if (hwnd && !win.isMinimized(hwnd)) win.minimize(hwnd)
    },
  },
}

/** Opens an app and resolves with its window once it is in front. `cancelled()` ends the wait. */
async function open(id, cancelled) {
  const app = apps[id]
  let hwnd = id === 'steam' ? 0 : app.find()
  if (!hwnd) await app.start()
  const end = Date.now() + app.patience
  for (;;) {
    if (cancelled()) return 0
    hwnd = app.find()
    if (hwnd && (id !== 'steam' || win.isFullScreen(hwnd))) break
    if (Date.now() > end) throw new Error('no window')
    await wait(250)
  }
  win.bringForward(hwnd)
  if (app.f11) fillScreen(hwnd, cancelled)
  return hwnd
}

/** Stremio opens in a window; its own F11 fills the screen once its page has loaded. Most players do the same. */
async function fillScreen(hwnd, cancelled) {
  for (let i = 0; i < 12; i++) {
    await wait(i === 0 ? 400 : 1500)
    if (cancelled() || !win.isOpen(hwnd) || win.isFullScreen(hwnd)) return
    if (win.foreground() === hwnd) win.press(win.F11)
  }
}

/** What the first tile shows when it is not Stremio: { name, icon }. */
async function ownTile() {
  if (!own) return null
  let icon = ''
  for (const read of [() => own.icon && nativeImage.createFromPath(own.icon), () => fs.existsSync(own.path) && electron.getFileIcon(own.path, { size: 'large' })]) {
    try {
      const image = await read()
      if (image && !image.isEmpty()) {
        icon = image.toDataURL()
        break
      }
    } catch {} // no such picture: the next one, and a letter at last
  }
  return { name: String(own.name || path.win32.parse(own.path).name).slice(0, 24), icon }
}

module.exports = { apps, open, ownTile }
