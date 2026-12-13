// Pressing syncmedia again in Moonlight: Sunshine only reconnects, or starts a second copy. Off-screen.
import { mkdtempSync, writeFileSync, appendFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { start, sleep } from './cdp.mjs'
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
const data = mkdtempSync(tmpdir() + '/salon-'); const log = data + '/sunshine.log'; writeFileSync(log, 'Info: CLIENT CONNECTED\n')
const env = { SUNSHINE_APP_ID: '1', SALON_SUNSHINE_LOG: log }
const times = (s) => s.log().split('connected home').length - 1
const copy = async (env) => { const s = await start('800x480', { data, env }); s.child.removeAllListeners('exit'); s.ended = ''; s.child.on('exit', (code) => (s.ended = `code ${code}`)); return s }
const first = await copy(env); await first.attach((u) => u.includes('index.html')); await sleep(1500)
ok('an old connection is not news', times(first) === 0)
appendFileSync(log, 'Info: CLIENT CONNECTED\n'); await sleep(1000); ok('a connection brings it back', times(first) === 1, times(first))
appendFileSync(log, 'Info: CLIENT DISCONNECTED\n'); await sleep(1000); ok('a disconnection does not', times(first) === 1)
writeFileSync(log, 'x CLIENT CONNECTED\n'); await sleep(1000); ok('a new log is read from its start', times(first) === 2)
const plain = await copy({ SALON_SUNSHINE_LOG: log }); await sleep(4000); ok('opened twice by hand: the second one leaves', plain.ended === 'code 0', plain.ended)
first.stop(); await sleep(3000)
const alone = await copy({ SALON_SUNSHINE_LOG: log }); await alone.attach((u) => u.includes('index.html')); await sleep(1500)
const second = await copy(env); await sleep(7000); ok('started by Sunshine beside an open one: it stays', second.ended === '', second.ended)
ok('waiting bothers nobody', times(alone) === 0)
appendFileSync(log, 'Info: CLIENT CONNECTED\n'); await sleep(1500); ok('and passes the connection on', times(alone) === 1, times(alone))
alone.stop(); await sleep(6000); ok('it leaves with the first one', second.ended === 'code 0', second.ended); if (!second.ended) second.child.kill()
console.log(bad ? `${bad} FAILED` : 'again: ok'); process.exit(bad ? 1 : 0)
