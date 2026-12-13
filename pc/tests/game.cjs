// A stand-in for a game: another program that fills the screen. HIDE=1: it hides the pointer, as games do while you aim.
const { app, BrowserWindow } = require('electron')
app.setPath('userData', process.env.SALON_DATA)
app.whenReady().then(() => {
  const w = new BrowserWindow({ fullscreen: true, frame: false, title: 'pretend game', backgroundColor: '#20402a' })
  w.loadURL('data:text/html,' + encodeURIComponent(`<body style="margin:0;height:100vh;background:#20402a;color:#fff;font:60px sans-serif;display:grid;place-items:center;${process.env.HIDE ? 'cursor:none' : ''}">pretend game`)); w.focus()
})
