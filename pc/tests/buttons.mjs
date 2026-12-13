// Back and Home in YouTube, pressed as a finger through Moonlight does: a mouse click, or a touch.
import { mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { start, sleep } from './cdp.mjs'
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, yes ? '' : more) }
const data = mkdtempSync(tmpdir() + '/salon-')
writeFileSync(data + '/settings.json', JSON.stringify({ youtube: { default_guest_mode: true } }))
const size = process.argv[2] ?? '1920x1080'
const salon = await start(size, { data })
const page = await salon.attach((u) => u.includes('index.html')); await sleep(1500)
await page.run("document.querySelectorAll('.tile')[2].getBoundingClientRect().toJSON()").then((r) => page.click(r.x + r.width / 2, r.y + r.height / 2))
const tv = await salon.attach((u) => u.includes('youtube.com/tv'), 30)
const until = async (test, seconds = 12) => { for (let i = 0; i < seconds * 5; i++) { if (await tv.run(test).catch(() => false)) return true; await sleep(200) } return false }
const HOME = "location.hash === '#/' && document.body.className.includes('TYPE_BROWSE')"
const WATCH = "location.hash.includes('watch') && document.body.className.includes('TYPE_WATCH') && document.querySelector('video')?.currentTime > 0.5"
const where = () => tv.run("location.hash + ' ' + document.body.className.split(' ')[0]")
const on = () => tv.run("document.getElementById('sm-buttons')?.classList.contains('on') === true")
const at = (name) => tv.run(`(() => { const r = document.querySelector('#sm-buttons [data-do=${name}]').getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2] })()`)
const tap = async (name) => { const [x, y] = await at(name); await tv.click(x, y) }
const touch = async (name) => { const [x, y] = await at(name); await tv.send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }); await sleep(60); await tv.send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }) }
const cmd = (c) => tv.run(`(() => { for (const k in _yttv) { const i = _yttv[k]?.instance; if (i?.resolveCommand) return String(i.resolveCommand(${JSON.stringify(c)})) } })()`)
// YouTube sometimes drops a link that arrives while its home still loads. Only the tests start videos this way.
const watch = async () => { for (let i = 0; i < 2; i++) { await page.run("salon.go('youtube', 'aqz-KE-bpKQ')"); if (await until(WATCH, 12)) return true } return false }
const channel = async () => { await cmd({ browseEndpoint: { browseId: 'UCBR8-60-B28hp2BmDPdntcQ' } }); await until("location.hash.includes('c=UC')"); await sleep(3500) }
const away = () => page.run("document.querySelector('.stage').className.includes('opening')")

ok('YouTube starts at its home', await until(HOME, 30), await where()); await sleep(4000)
ok('no buttons there: nothing to go back to', !(await on())); await tv.shot('btn-home')
await channel(); ok('they show on a channel', await on()); await tv.shot('btn-channel')
await tap('home'); ok('Home leads home from a channel', await until(HOME), await where()); await sleep(1500); ok('and they are gone', !(await on()))
await channel(); await touch('back'); ok('Back too, with a touch', await until(HOME), await where())
await sleep(1500); ok('a video starts', await watch(), await where()); await sleep(6000)
ok('nothing over a video that is left alone', !(await on())); await tv.shot('btn-video')
await tv.mouse('move', 300, 300, 0); await sleep(400); ok('a touch brings them out', await on())
await tv.click(Math.round(size.split('x')[0] * 0.5), Math.round(size.split('x')[1] * 0.4)); await sleep(900); await tv.shot('btn-video-touched')
ok('still the video', await tv.run("location.hash.includes('watch')"), await where())
await tv.run("document.querySelector('video').pause()"); await sleep(5500); ok('they stay while it is paused', await on())
await sleep(500); await tap('home'); ok('Home leads home from a video', await until(HOME), await where()); await sleep(2500)
ok('and the video no longer plays', await tv.run("[...document.querySelectorAll('video')].every((v) => v.paused || v.muted || !v.src || !location.hash.includes('watch'))")); await tv.shot('btn-home-again')
await watch(); await sleep(500); await tv.mouse('move', 310, 300, 0); await sleep(400)
{ const [x, y] = await at('back'); await tv.click(x, y); await tv.click(x, y); await sleep(700); await tv.click(x, y) }
ok('Back pressed three times stops at home', await until(HOME), await where()); await sleep(2500); ok('and YouTube is still open', (await away()) && (await tv.run(HOME)), await where())
await cmd({ searchEndpoint: { query: '' } }); await until("location.hash.includes('search')"); await sleep(2500); await tv.shot('btn-search')
ok('they show on the search page', await on(), await where()); await tap('home'); ok('Home leads home from a search', await until(HOME), await where())
await channel(); { const [x, y] = await at('home'); await tv.mouse('down', x, y); await tv.mouse('move', x - 400, y + 300); await tv.mouse('up', x - 400, y + 300) } await sleep(1500)
ok('slid off the button: nothing happens', await tv.run("location.hash.includes('c=UC')"), await where())
await tv.key('ArrowDown'); await sleep(400); ok('a keyboard hides them', !(await on())); await tv.mouse('move', 320, 300, 0); await sleep(400); ok('a pointer brings them back', await on())
ok('no errors of ours', !tv.console.some((l) => /youtube-buttons|sm-buttons/.test(l)), tv.console.join(' '))
console.log(bad ? `${bad} FAILED` : 'buttons: ok'); await salon.stop(); process.exit(bad ? 1 : 0)
