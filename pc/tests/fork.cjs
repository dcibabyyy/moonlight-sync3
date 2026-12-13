// Run by Electron itself: the listener starts as its own process, from the folder or the packed app given.
process.on('uncaughtException', (e) => { require('fs').writeSync(1, 'failed ' + e.stack); process.exit(1) })
const { app, utilityProcess } = require('electron')
const path = require('path')
app.whenReady().then(() => {
  const child = utilityProcess.fork(path.join(process.env.FROM, 'electron', 'fingers.js'))
  const end = (text, code) => { console.log(text); child.kill(); setTimeout(() => app.exit(code), 300) }
  child.on('message', (m) => m.listening && end('fork: ok', 0))
  child.on('exit', (code) => console.log('listener ended', code))
  child.postMessage({ hwnd: 1, width: 1920, height: 1080, rows: false })
  setTimeout(() => end('fork: FAILED', 1), 8000)
})
