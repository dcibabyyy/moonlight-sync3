// YouTube: its own TV interface in a view of Salon's window, without the ads.
// The identity and the page patches are VacuumTube's (MIT, vendor/vacuumtube); this file
// replaces VacuumTube's main process with the few answers those patches ask for.
const { WebContentsView, session, ipcMain, shell } = require('electron')
const crypto = require('crypto')
const path = require('path')
const ua = require('../vendor/vacuumtube/src/ua.js')
const settings = require('./settings')

const HOME = 'https://www.youtube.com/tv'

const defaults = {
  volume: 100, adblock: true, sponsorblock: true, sponsorblock_uuid: crypto.randomUUID(),
  sponsorblock_skip_sponsor: true, sponsorblock_skip_selfpromo: false, sponsorblock_skip_interaction: false,
  sponsorblock_skip_intro: false, sponsorblock_skip_outro: false, sponsorblock_skip_preview: false,
  sponsorblock_skip_hook: false, sponsorblock_skip_filler: false, dearrow: false, dislikes: false,
  remove_super_resolution: false, hide_shorts: false, block_continue_watching: true,
  h264ify: false, h264ify_disable_webm: true, h264ify_disable_vp8: true, h264ify_disable_vp9: true, h264ify_disable_av1: true,
  unlock_resolution: false, hardware_decoding: true, wayland_hdr: false, low_memory_mode: false, fullscreen: true,
  features_enabled: false, music_mode_feature: false, music_mode: false, ultrawide_feature: false, remaining_time_feature: false,
  no_window_decorations: true, keep_on_top: false, pause_on_blur: true, default_guest_mode: false, userstyles: false,
  disabled_userstyles: [], touch_overlay: false, controller_support: true, device_discoverability: false, auto_update: false,
  screensaver_enabled: false, screensaver_timeout: 5, screensaver_dim_percentage: 75,
}

let view = null
let host = null
let shown = false

const config = () => ({ ...defaults, ...settings.get().youtube, adblock: !process.env.SALON_ADS, sponsorblock: settings.get().sponsors, device_discoverability: false, auto_update: false })

function setup(window) {
  host = window
  const id = settings.get().youtube.sponsorblock_uuid
  if (!id) settings.set({ youtube: { ...settings.get().youtube, sponsorblock_uuid: defaults.sponsorblock_uuid } })

  const web = session.fromPartition('persist:youtube')
  web.setPermissionRequestHandler((_contents, permission, answer) => answer(permission === 'fullscreen'))
  web.webRequest.onBeforeRequest({ urls: ['*://csp.withgoogle.com/*'] }, (_details, answer) => answer({ cancel: true }))
  web.webRequest.onBeforeSendHeaders((details, answer) => {
    ua.applyToRequestHeaders(new URL(details.url), details.requestHeaders)
    answer({ requestHeaders: details.requestHeaders })
  })
  web.webRequest.onHeadersReceived((details, answer) => {
    if (new URL(details.url).host !== 'www.youtube.com') return answer({})
    const headers = details.responseHeaders
    delete headers['content-security-policy-report-only']
    const policy = headers['content-security-policy']
    if (policy) headers['content-security-policy'] = policy.map(relax)
    answer({ responseHeaders: headers })
  })

  // What the page patches ask their main process.
  ipcMain.on('get-config', (event) => (event.returnValue = config()))
  ipcMain.on('set-config', (event, change) => {
    settings.set({ youtube: { ...settings.get().youtube, ...change } })
    if ('sponsorblock' in change) settings.set({ sponsors: !!change.sponsorblock })
    event.returnValue = config()
    push()
  })
  ipcMain.on('can-auto-update', (event) => (event.returnValue = false))
  ipcMain.on('get-userstyles-path', (event) => (event.returnValue = ''))
  ipcMain.handle('get-userstyles', () => [])
  ipcMain.handle('is-focused', () => shown && host.isFocused())
  ipcMain.handle('is-steam', () => false)
  ipcMain.handle('get-deeplink', () => null)
  ipcMain.handle('reload', () => view?.webContents.reload())
  ipcMain.handle('request-microphone-permission', () => false)
  ipcMain.handle('get-about-info', () => ({ version: require('../vendor/vacuumtube/package.json').version, canAutoUpdate: false, status: 'idle' }))
  ipcMain.handle('open-project-page', () => shell.openExternal('https://github.com/shy1132/VacuumTube'))
  for (const unused of ['set-fullscreen', 'set-on-top', 'relaunch-app', 'open-userstyles-folder', 'download-update', 'install-update', 'open-release-page', 'open-update-download', 'check-for-updates'])
    ipcMain.handle(unused, () => null)

  host.on('resize', place)
  host.on('focus', () => shown && view?.webContents.send('focus'))
}

/** The page patches need inline styles and the sponsor database; YouTube's policy allows neither. */
function relax(policy) {
  const add = (text, name, extra, clean) => text.replace(new RegExp(`${name}\\s([^;]*)`), (_all, old) => `${name} ${clean ? old.replace(/'nonce-[^']*'/g, '') : old} ${extra}`)
  let text = policy.replace(/require-trusted-types-for\s+'script';?\s*/g, '')
  text = add(text, 'style-src', "'unsafe-inline' data: *", true)
  text = add(text, 'font-src', '* data:')
  text = add(text, 'connect-src', 'sponsor.ajay.app data:')
  return add(text, 'img-src', 'data:')
}

const push = () => view?.webContents.send('config-update', config())

/** YouTube's TV page is drawn for 16:9 and breaks in any other shape. */
function place() {
  if (!view) return
  const [w, h] = host.getContentSize()
  const width = Math.min(w, Math.round((h * 16) / 9))
  const height = Math.min(h, Math.round((w * 9) / 16))
  view.setBounds({ x: Math.round((w - width) / 2), y: Math.round((h - height) / 2), width, height })
}

async function create() {
  view = new WebContentsView({
    webPreferences: {
      partition: 'persist:youtube',
      preload: path.join(__dirname, 'youtube-preload.js'),
      // The patches replace the page's own functions, so they share its world. The page itself gets no Node.
      contextIsolation: false, nodeIntegration: false, sandbox: false, nodeIntegrationInSubFrames: true,
      spellcheck: false, backgroundThrottling: true,
    },
  })
  view.setBackgroundColor('#0f0f0f')
  const contents = view.webContents
  contents.on('preload-error', (_event, _file, error) => console.error('youtube patches failed', error.message))
  contents.setWindowOpenHandler(() => ({ action: 'deny' }))
  contents.on('will-navigate', (event, url) => {
    if (!/(^|\.)(youtube|google)\.com$/.test(new URL(url).hostname)) event.preventDefault()
  })
  contents.on('render-process-gone', () => {
    const old = view
    view = null
    shown = false
    host.contentView.removeChildView(old)
    module.exports.onGone?.()
  })
  await contents.loadURL('about:blank') // The identity can only be set once there is a page.
  await ua.applyToWebContents(contents)
  await contents.loadURL(HOME, { userAgent: ua.userAgent })
}

/** `video`: the id of a video to start with. */
async function open(video) {
  if (!view) {
    try {
      await create()
    } catch (error) {
      // A redirect inside the TV page aborts the first load; anything else is a real failure.
      if (error.code !== 'ERR_ABORTED') {
        close()
        throw error
      }
    }
  }
  if (!view) throw new Error('YouTube closed')
  shown = true
  place()
  host.contentView.addChildView(view)
  view.webContents.focus()
  view.webContents.send('focus')
  if (/^[\w-]{11}$/.test(video ?? '')) view.webContents.send('deeplink', `https://www.youtube.com/watch?v=${video}`)
}

/** Out of sight, paused, and still there: coming back is instant. */
function hide() {
  if (!view || !shown) return
  shown = false
  view.webContents.send('blur')
  view.webContents.executeJavaScript("document.querySelectorAll('video').forEach((v) => v.pause())").catch(() => {})
  host.contentView.removeChildView(view)
}

function close() {
  if (!view) return
  const old = view
  shown = false
  view = null
  host.contentView.removeChildView(old)
  old.webContents.close()
}

async function save() {
  const web = session.fromPartition('persist:youtube')
  web.flushStorageData()
  await web.cookies.flushStore()
}

module.exports = { setup, save, open, hide, close, push, isShown: () => shown, contents: () => view?.webContents }
