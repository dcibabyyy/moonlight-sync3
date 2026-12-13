// YouTube's TV page asks to close itself when you leave it: here that means "go home".
const { ipcRenderer } = require('electron')

window.close = () => ipcRenderer.send('home')
require('./youtube-buttons.js') // before the patches: its buttons hear a touch first
require('../vendor/vacuumtube/src/preload/index.js')
