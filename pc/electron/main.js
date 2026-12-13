// Salon: one full-screen window, one small handle that leads back to it.
const { app, BrowserWindow, ipcMain, protocol, net, screen, globalShortcut, utilityProcess } = require('electron')
const path = require('path')
const { pathToFileURL } = require('url')

app.setName('Salon') // The folder of the settings and of the YouTube sign-in: it keeps the app's first name.
if (process.env.SALON_DATA) app.setPath('userData', process.env.SALON_DATA) // tests only
// SALON_SIZE=800x480: a window of that size beyond the screen's edge, which never takes the focus.
const TEST = process.env.SALON_SIZE?.split('x').map(Number)
if (TEST) app.commandLine.appendSwitch('disable-features', 'CalculateNativeWinOcclusion')
app.commandLine.appendSwitch('autoplay-policy', 'no-user-gesture-required')

const sunshine = require('./sunshine')
if (!app.requestSingleInstanceLock()) {
  if (sunshine.started) sunshine.standIn()
  else app.exit(0)
  return
}

const settings = require('./settings')
const youtube = require('./youtube')
const win = require('./win32')
const { apps, open, ownTile } = require('./apps')

const DIST = path.join(__dirname, '..', 'dist')
const PEEK = 3500           // the handle is shown this long after the last touch or mouse move

protocol.registerSchemesAsPrivileged([{ scheme: 'salon', privileges: { standard: true, secure: true, supportFetchAPI: true } }])

let window = null
let handle = null
let away = null             // { id, hwnd }: what is open instead of the home screen
let turn = 0                // goes up on every open and every return: late answers are ignored
let expanded = false
let closing = 0
let keys = null             // the keyboard for the apps that have none
let fingers = null          // see fingers.js
let aimed = ''

const state = () => ({
  settings: { backdrop: settings.get().backdrop, clock24: settings.get().clock24, sponsors: settings.get().sponsors, startup: app.getLoginItemSettings().openAtLogin },
  installed: { stremio: apps.stremio.installed(), steam: apps.steam.installed(), own: !!apps.own?.installed(), youtube: true },
})
const tell = (channel, value) => window && !window.isDestroyed() && window.webContents.send(channel, value)

async function go(id, video) {
  if (away?.id === 'youtube' && id === 'youtube' && video) return youtube.open(video)
  if (away || !(id === 'youtube' || apps[id])) return
  const mine = ++turn
  const cancelled = () => mine !== turn
  away = { id, hwnd: 0 }
  tell('opening', id)
  // A test copy never opens another program: somebody may be using this PC.
  if (TEST && id !== 'youtube') return console.log('pretended to open', id)
  try {
    if (id === 'youtube') await youtube.open(video)
    else {
      const hwnd = await open(id, cancelled)
      if (cancelled()) return
      away.hwnd = hwnd
    }
    if (cancelled()) return id === 'youtube' && youtube.hide()
    console.log('opened', id, away.hwnd ? `${win.programOf(away.hwnd)} "${win.titleOf(away.hwnd)}" full:${win.isFullScreen(away.hwnd)}` : '')
    tell('opened', id)
  } catch (error) {
    if (cancelled()) return
    console.error(id, error.message)
    home()
    tell('failed', id)
  }
}

function home() {
  const was = away
  turn++
  away = null
  collapse()
  handle.hide()
  keys.hide()
  aim(0)
  if (was?.id === 'youtube') youtube.hide()
  else if (was?.hwnd && win.isOpen(was.hwnd)) apps[was.id].leave(was.hwnd)
  tell('home')
  if (TEST) return
  if (!window.isVisible()) window.show()
  if (window.isMinimized()) window.restore()
  window.focus()
  window.webContents.focus()
  front()
  // The app being left may still put a window of its own on top while it goes.
  const mine = turn
  if (was?.hwnd) for (const ms of [300, 800, 1600, 3000]) setTimeout(() => {
    if (mine !== turn) return
    apps[was.id].tidy?.()
    if (apps[was.id].programs.test(win.programOf(win.foreground()))) front()
  }, ms)
}

const front = () => win.bringForward(own())

// ---- the handle at the right edge ----

function placeHandle() {
  const { bounds } = screen.getPrimaryDisplay()
  const w = Math.round(bounds.height * (expanded ? 0.22 : 0.085))
  const h = Math.round(bounds.height * (expanded && apps[away?.id]?.keys ? 0.46 : 0.24)) // room for the keyboard's button
  handle.setBounds({ x: TEST ? -6000 : bounds.x + bounds.width - w, y: bounds.y + Math.round((bounds.height - h) / 2), width: w, height: h })
}

function collapse() {
  if (!expanded) return
  expanded = false
  handle.webContents.send('expanded', false)
  placeHandle()
}

// ---- typing in Stremio or your own app: YouTube and Steam bring their own keyboard ----

function showKeys(yes) {
  if (!yes || !apps[away?.id]?.keys) return keys.hide()
  collapse()
  const { bounds } = screen.getPrimaryDisplay()
  const h = Math.round(bounds.height * 0.44)
  keys.setBounds({ x: TEST ? -6000 : bounds.x, y: bounds.y + bounds.height - h, width: bounds.width, height: h })
  keys.showInactive()
  keys.setAlwaysOnTop(true, 'screen-saver')
}

const VK = { back: 0x08, enter: 0x0d, left: 0x25, right: 0x27 }
function typed({ text, key }) {
  if (TEST) return console.log('pretended to type', text ?? key)
  if (!apps[away?.id]?.keys || !apps[away.id].programs.test(win.programOf(win.foreground()))) return
  if (VK[key]) win.press(VK[key])
  else if (typeof text === 'string' && text.length < 5) win.type(text)
}

// ---- a finger that comes through Moonlight scrolls ----

function aim(hwnd) {
  if (TEST) return
  const { bounds, scaleFactor } = screen.getPrimaryDisplay()
  const how = { hwnd: Number(hwnd), width: Math.round(bounds.width * scaleFactor), height: Math.round(bounds.height * scaleFactor) }
  if (JSON.stringify(how) === aimed) return
  if (!hwnd && !fingers) return
  if (!fingers) {
    fingers = utilityProcess.fork(path.join(__dirname, 'fingers.js'), [], { serviceName: 'syncmedia fingers' })
    fingers.on('message', ({ tapped, text, listening, trouble }) => {
      if (tapped) showKeys(text)
      else console.log(trouble ?? (listening && 'listening for fingers'))
    })
    fingers.on('exit', () => {
      fingers = null
      aimed = ''
    })
  }
  aimed = JSON.stringify(how)
  fingers.postMessage(how)
}

const own = () => Number(window.getNativeWindowHandle().readBigInt64LE())

/** Is this one of the windows syncmedia itself opened? */
const isMine = (hwnd) => (away.id === 'youtube' ? hwnd === own() : apps[away.id].programs.test(win.programOf(hwnd)))
/** A game, a player: anything else that fills the screen. The desktop fills it too. */
const isFull = (hwnd) => !!hwnd && hwnd !== own() && win.isFullScreen(hwnd) && win.programOf(hwnd) !== 'explorer.exe'

let gone = 0
let mine = false            // what is in front: ours,
let full = false            // or something else that fills the screen
function watch() {
  if (!away || (away.id !== 'youtube' && !away.hwnd && !TEST)) return
  const front = win.foreground()
  mine = TEST || isMine(front)
  full = !mine && isFull(front)
  if (away.hwnd) {
    // Closed, hidden in the tray or Big Picture left: the home screen comes back by itself.
    const current = win.isOpen(away.hwnd) ? away.hwnd : apps[away.id].find()
    if (current) {
      away.hwnd = current
      gone = 0
    } else if (!full && ++gone > 5) {
      gone = 0
      return home()
    }
  }
  aim(!mine ? 0 : away.id === 'youtube' ? own() : away.hwnd)
  if (!mine && keys.isVisible()) keys.hide()
  showHandle()
}

/** The grip shows for a moment after any touch; over a game only once the pointer is at the edge. */
function showHandle() {
  const used = TEST || win.idleFor() < (expanded ? PEEK + 1500 : PEEK)
  const wanted = !!away && !keys.isVisible() && used && (mine || (full && expanded))
  if (wanted && !handle.isVisible()) {
    placeHandle()
    handle.showInactive()
    handle.setAlwaysOnTop(true, 'screen-saver')
  } else if (!wanted && handle.isVisible()) {
    collapse()
    handle.hide()
  }
}

function expand() {
  clearTimeout(closing)
  if (expanded || !away) return
  expanded = true
  placeHandle()
  handle.webContents.send('expanded', apps[away.id]?.keys ? 'keys' : 'house')
  showHandle()
}

/** The pointer at the middle of the right edge brings out the house, whatever program is in front. */
let edged = false
let outside = 0
function edge() {
  if (TEST || !away || keys.isVisible() || !(mine || full)) return
  const { x, y } = screen.getCursorScreenPoint()
  if (expanded) {
    const h = handle.getBounds()
    if (x >= h.x && y >= h.y && y < h.y + h.height) outside = 0
    else if (!outside) outside = Date.now()
    else if (Date.now() - outside > 1500) collapse() // long enough to pull the house out first
    return
  }
  outside = 0
  const { bounds: b } = screen.getPrimaryDisplay()
  const at = x >= b.x + b.width - b.height * 0.05 && x < b.x + b.width && Math.abs(y - b.y - b.height / 2) < b.height * 0.13
  // Left there by an earlier touch, it does not open again and again. A game that hides the pointer is being played.
  if (at && !edged && win.idleFor() < 400 && (mine || win.pointerShown())) expand()
  edged = at
}

// ---- start and end ----

const clocks = []
let quitting = false
async function quit(event) {
  event?.preventDefault?.()
  if (quitting) return
  quitting = true
  clocks.splice(0).forEach(clearInterval)
  away = null
  turn++
  fingers?.kill()
  settings.flush()
  for (const each of [keys, handle, window]) each.hide()
  // The YouTube sign-in is written to the disk first, but never waited for long.
  await Promise.race([youtube.save(), new Promise((done) => setTimeout(done, 1500))])
  app.exit(0)
}

// An error belongs in a file, not in a window over somebody's film.
process.on('uncaughtException', (error) => {
  console.error(error)
  try { require('fs').appendFileSync(path.join(app.getPath('userData'), 'errors.log'), `${new Date().toISOString()} ${error.stack}\n`) } catch {}
})

function create() {
  window = new BrowserWindow({
    title: 'syncmedia', show: false, frame: false, backgroundColor: '#04060b', autoHideMenuBar: true,
    icon: path.join(__dirname, '..', 'build', 'icon.ico'),
    ...(TEST ? { width: TEST[0], height: TEST[1], x: -6000, y: 0, skipTaskbar: true } : { fullscreen: true }),
    webPreferences: { preload: path.join(__dirname, 'preload.js'), backgroundThrottling: true },
  })
  window.once('ready-to-show', () => (TEST ? window.showInactive() : window.show()))
  window.webContents.setWindowOpenHandler(() => ({ action: 'deny' }))
  window.webContents.on('will-navigate', (event) => event.preventDefault())
  window.loadURL('salon://app/index.html')

  handle = new BrowserWindow({
    title: 'syncmedia', show: false, frame: false, transparent: true, resizable: false, focusable: false, skipTaskbar: true,
    alwaysOnTop: true, hasShadow: false, roundedCorners: false, width: 90, height: 260,
    webPreferences: { preload: path.join(__dirname, 'preload.js'), backgroundThrottling: false },
  })
  handle.loadURL('salon://app/handle.html')

  keys = new BrowserWindow({
    title: 'syncmedia', show: false, frame: false, backgroundColor: '#0b0f17', resizable: false, focusable: false, skipTaskbar: true,
    alwaysOnTop: true, hasShadow: false, roundedCorners: false, width: 800, height: 220,
    webPreferences: { preload: path.join(__dirname, 'preload.js'), backgroundThrottling: false },
  })
  keys.loadURL('salon://app/keys.html')

  // Moonlight's "Quit" closes every window at once, in any order: from then on nothing may use them.
  for (const each of [window, handle, keys]) each.on('close', quit)
}

app.whenReady().then(() => {
  protocol.handle('salon', (request) => {
    const file = path.normalize(path.join(DIST, decodeURIComponent(new URL(request.url).pathname)))
    if (!file.startsWith(DIST + path.sep)) return new Response('', { status: 404 })
    return net.fetch(pathToFileURL(file).toString())
  })
  create()
  youtube.setup(window)
  youtube.onGone = home

  ipcMain.handle('state', async () => ({ ...state(), own: await ownTile() }))
  ipcMain.on('go', (_event, id, video) => go(id, video))
  ipcMain.on('home', home)
  // The same button held inside a game belongs to the game.
  ipcMain.on('pad-home', () => away && (away.id === 'youtube' || apps[away.id].programs.test(win.programOf(win.foreground()))) && home())
  ipcMain.on('handle', () => {
    expand()
  })
  // Let go of: it waits a moment for a tap, then closes.
  ipcMain.on('handle-rest', (_event, ms) => {
    clearTimeout(closing)
    closing = setTimeout(collapse, Number(ms) || 4000)
  })
  ipcMain.on('keys', (_event, yes) => showKeys(!!yes))
  ipcMain.on('type', (_event, what) => typed(what))
  ipcMain.handle('set', (_event, change) => {
    if ('startup' in change) app.setLoginItemSettings({ openAtLogin: !!change.startup })
    const { startup, ...rest } = change
    settings.set(rest)
    if ('sponsors' in rest) youtube.push()
    return state()
  })
  ipcMain.on('quit', quit)

  globalShortcut.register('Control+Alt+Home', home)
  screen.on('display-metrics-changed', placeHandle) // Sunshine may change the resolution while streaming.
  clocks.push(setInterval(watch, 300), setInterval(edge, 40))
  if (sunshine.started) clocks.push(sunshine.watch(connected))
})

app.on('second-instance', (_event, _line, _folder, extra) => {
  if (extra?.why === 'waiting') return
  if (extra?.why === 'connected') connected()
  else home()
})

/** Somebody pressed syncmedia in Moonlight: show it, unless one of its apps or a game is in front already. */
function connected() {
  console.log('connected', away?.id ?? 'home')
  if (TEST) return
  const now = win.foreground()
  if (now === own() || (away && (isMine(now) || isFull(now)))) return
  if (away?.hwnd && win.isOpen(away.hwnd)) win.bringForward(away.hwnd)
  else if (away?.id === 'youtube') front()
  else if (!away) home()
}
app.on('before-quit', quit)
app.on('will-quit', () => {
  globalShortcut.unregisterAll()
  settings.flush()
  fingers?.kill()
})
