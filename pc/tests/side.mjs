// The grip comes out when the pointer is on it, the house leads home, Stremio's keyboard types; YouTube turns by rows.
import { start, sleep } from './cdp.mjs'
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
const salon = await start(process.env.SIZE ?? '1280x720')
const page = await salon.attach((u) => u.includes('index.html')); await sleep(2500)
const away = () => page.run("document.querySelector('.stage').className.includes('opening')")
const tile = async (i) => { const r = await page.run(`document.querySelectorAll('.tile')[${i}].getBoundingClientRect().toJSON()`); await page.click(r.x + r.width / 2, r.y + r.height / 2) }
await tile(0); await sleep(1200); ok('Stremio (pretended)', await away())
const handle = await salon.attach((u) => u.includes('handle.html')), keys = await salon.attach((u) => u.includes('keys.html'))
const open = () => handle.run("document.documentElement.classList.contains('open')")
const size = () => handle.run('[innerWidth, innerHeight]')
const spot = (what) => handle.run(`(() => { const r = document.querySelector('${what}').getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2] })()`)
let [w, h] = await size(); await handle.shot('side-1')
await handle.mouse('move', w - 12, h / 2, 0); await sleep(700)
ok('pointing at the grip brings the house', await open()); await handle.shot('side-2')
let [x, y] = await spot('#keys'); await handle.mouse('move', x, y, 0); await handle.mouse('down', x, y); await handle.mouse('up', x, y); await sleep(700)
ok('its keyboard opens', (await keys.run('document.visibilityState')) === 'visible' && (await keys.run('innerWidth')) > 1200, await keys.run('[innerWidth, innerHeight].join()')); await keys.shot('side-keys')
const press = async (name, ms = 30) => { const r = await keys.run(`document.querySelector(\`[aria-label="${name}"]\`).getBoundingClientRect().toJSON()`); const at = [r.x + r.width / 2, r.y + r.height / 2]; await keys.mouse('move', ...at, 0); await keys.mouse('down', ...at); if (name === 'q') await keys.shot('side-keys-down'); await sleep(ms); await keys.mouse('up', ...at) }
for (const k of ['q', 'p', "'", '7', 'Space', 'Search']) await press(k); await press('Delete', 800); await sleep(200)
const said = salon.log().split('\n').filter((l) => l.includes('pretended to type')).map((l) => l.trim().replace('pretended to type ', '').replace('pretended to type', 'space'))
ok('what it types', said.slice(0, 6).join(',') === "q,p,',7,space,enter" && said.filter((s) => s === 'back').length >= 4, said.join(','))
await press('Hide the keyboard'); await sleep(400); ok('and hides', await away())
// A tap, as Moonlight's touchscreen mode sends it: the pointer lands and presses at once.
await sleep(5200); [w, h] = await size(); ok('the house went back in', !(await open()))
await handle.mouse('move', w - 12, h / 2, 0); await handle.mouse('down', w - 12, h / 2); await sleep(60); await handle.mouse('up', w - 12, h / 2); await sleep(600)
ok('a tap brings it out, no more', (await open()) && (await away()))
;[x, y] = await spot('#body'); await handle.mouse('move', x, y, 0); await handle.mouse('down', x, y); await sleep(60); await handle.mouse('up', x, y); await sleep(900)
ok('a tap on the house: home', !(await away()))
// YouTube.
await tile(2); const tv = await salon.attach((u) => u.includes('youtube.com/tv'), 30); await sleep(9000)
ok("no keyboard button there", !(await handle.run("document.documentElement.classList.contains('typing')")))
const focus = () => tv.run("(() => { const e = document.querySelector('.zylon-focus:not(:has(.zylon-focus))') ?? document.activeElement; const r = e?.getBoundingClientRect(); return r ? [Math.round(r.x), Math.round(r.y), (e.innerText ?? '').slice(0, 30).replace(/\\n/g, ' ')].join() : '' })()")
const wheel = (deltaX, deltaY) => tv.send('Input.dispatchMouseEvent', { type: 'mouseWheel', x: 640, y: 400, deltaX, deltaY })
const f0 = await focus(); await wheel(0, 120); await sleep(900); const f1 = await focus(); await wheel(0, 120); await sleep(900); const f2 = await focus(); await wheel(0, -120); await sleep(900); const f3 = await focus()
ok('YouTube answers the wheel', new Set([f0, f1, f2]).size > 1, [f0, f1, f2, f3].join(' / ')); await tv.shot('side-tv')
ok('no errors', !page.console.length && !handle.console.length && !keys.console.length, page.console.concat(handle.console, keys.console).join(' '))
console.log(bad ? `${bad} FAILED` : 'side: ok'); await salon.stop(); process.exit(bad ? 1 : 0)
