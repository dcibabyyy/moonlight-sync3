// When Sunshine started us, it only starts us once: pressing syncmedia in Moonlight again merely reconnects,
// and shows whatever is on the screen. So a new connection brings syncmedia back to the front.
const { app } = require('electron')
const fs = require('fs')
const path = require('path')

const LOG = process.env.SALON_SUNSHINE_LOG ?? path.join(process.env.ProgramFiles ?? '', 'Sunshine', 'config', 'sunshine.log')
const started = !!process.env.SUNSHINE_APP_ID

/** Calls `connected` whenever somebody connects. Reads only what Sunshine adds to its log. */
function watch(connected) {
  const size = () => { try { return fs.statSync(LOG).size } catch { return 0 } }
  let at = size()
  return setInterval(() => {
    const end = size()
    if (end < at) at = 0            // Sunshine was restarted: a new log
    if (end === at) return
    const text = Buffer.alloc(Math.min(end - at, 65536))
    try {
      const file = fs.openSync(LOG, 'r')
      fs.readSync(file, text, 0, text.length, end - text.length)
      fs.closeSync(file)
    } catch { return }
    at = end
    if (text.includes('CLIENT CONNECTED')) connected()
  }, 400)
}

/**
 * syncmedia was already open, so this second copy has nothing to show. It stays, without a window, for as long as the
 * first one is open: if it left at once, Sunshine would believe syncmedia open for ever.
 */
function standIn() {
  watch(() => app.requestSingleInstanceLock({ why: 'connected' }))
  setInterval(() => app.requestSingleInstanceLock({ why: 'waiting' }) && app.exit(0), 2000)
}

module.exports = { started, watch, standIn }
