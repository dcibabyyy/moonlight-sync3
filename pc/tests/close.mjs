// Closed from outside, as Moonlight's "Quit" does, with YouTube open: it ends at once and says nothing.
import { execFileSync } from 'node:child_process'
import { existsSync, readFileSync } from 'node:fs'
import { start, sleep } from './cdp.mjs'
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
for (const id of ['youtube', 'stremio', '']) {
  const s = await start('1280x720'); const page = await s.attach((u) => u.includes('index.html')); await sleep(1500)
  await page.run("salon.set({ backdrop: 'night' })"); if (id) await page.run(`salon.go('${id}')`); await sleep(id === 'youtube' ? 9000 : 1500)
  s.child.removeAllListeners('exit'); let ended = 0; const t = Date.now(); s.child.on('exit', (code) => (ended = `${Date.now() - t} ms, code ${code}`))
  try { execFileSync('taskkill', ['/PID', String(s.child.pid)], { stdio: 'ignore' }) } catch {}
  for (let i = 0; i < 60 && !ended; i++) await sleep(100)
  ok(`closed from ${id || 'the home screen'}`, ended && !/rror/.test(s.log().replace(/.*(GPU|gpu|DevTools).*/g, '')), ended || 'still there'); if (!ended) s.child.kill()
  ok('no error was written, settings were', !existsSync(s.data + '/errors.log') && readFileSync(s.data + '/settings.json', 'utf8').includes('night'))
}
console.log(bad ? `${bad} FAILED` : 'close: ok'); process.exit(bad ? 1 : 0)
