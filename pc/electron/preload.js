const { contextBridge, ipcRenderer } = require('electron')

contextBridge.exposeInMainWorld('salon', {
  state: () => ipcRenderer.invoke('state'),
  set: (change) => ipcRenderer.invoke('set', change),
  go: (id, video) => ipcRenderer.send('go', id, video),
  home: () => ipcRenderer.send('home'),
  padHome: () => ipcRenderer.send('pad-home'),
  handle: () => ipcRenderer.send('handle'),
  handleRest: (ms) => ipcRenderer.send('handle-rest', ms),
  keys: (yes) => ipcRenderer.send('keys', yes),
  type: (what) => ipcRenderer.send('type', what),
  quit: () => ipcRenderer.send('quit'),
  on: (channel, listener) => {
    if (!['opening', 'opened', 'failed', 'home', 'expanded'].includes(channel)) return () => {}
    const wrapped = (_event, value) => listener(value)
    ipcRenderer.on(channel, wrapped)
    return () => ipcRenderer.off(channel, wrapped)
  },
})
