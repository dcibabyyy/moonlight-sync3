// One page beyond the screen's edge, for tests/scroll.mjs.
const { app, BrowserWindow } = require('electron')
app.setPath('userData', process.env.SALON_DATA)
app.commandLine.appendSwitch('disable-features', 'CalculateNativeWinOcclusion')
app.whenReady().then(() => {
  const w = new BrowserWindow({ x: -6000, y: 0, width: 1920, height: 1080, frame: false, show: false, focusable: false, skipTaskbar: true, webPreferences: { backgroundThrottling: false } })
  w.webContents.setWindowOpenHandler(() => ({ action: 'deny' }))
  w.showInactive(); w.loadURL(process.env.PAGE)
})
