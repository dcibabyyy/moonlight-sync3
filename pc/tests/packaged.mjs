// The packaged app (SALON_EXE) off-screen: YouTube plays without ads, and the handle leads home.
import { mkdtempSync, writeFileSync, readFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { start, sleep } from './cdp.mjs'
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
const data = mkdtempSync(tmpdir() + '/salon-')
writeFileSync(data + '/settings.json', JSON.stringify({ youtube: { default_guest_mode: true } }))
const salon = await start('800x480', { data })
const page = await salon.attach((u) => u.includes('index.html'))
await sleep(3000); await page.shot('pack-home')
const away = () => page.run("document.querySelector('.stage').className.includes('opening')")
await page.run(`document.querySelectorAll('.tile')[2].getBoundingClientRect().toJSON()`).then((r) => page.click(r.x + r.width / 2, r.y + r.height / 2)); await sleep(7000)
const tv = await salon.attach((u) => u.includes('youtube.com/tv'))
ok('YouTube opens from its tile', await away())
await page.run("salon.go('youtube', 'aqz-KE-bpKQ')"); await sleep(9000)
const v = await tv.run("(() => { const v = document.querySelector('video'); return [v.currentTime, v.paused, !!document.querySelector('ytlr-ad-info-renderer, ytlr-skip-button-renderer')] })()")
ok('a video plays, no ad', v[0] > 3 && !v[1] && !v[2], JSON.stringify(v) + (v[0] > 3 ? '' : ' ' + (await tv.run("location.hash + ' ' + document.body.innerText.slice(0, 160).replace(/\\n+/g, ' | ')")))); await tv.shot('pack-video')
const handle = await salon.attach((u) => u.includes('handle.html'))
// The grip, with a finger: w is its width now; a pull is measured on the screen.
const down = async (dx = 0) => { const w = await handle.run('innerWidth'), h = await handle.run('innerHeight'); await handle.mouse('down', w - 14 + dx, h / 2); return [w - 14 + dx, h / 2] }
const open = () => handle.run("document.documentElement.classList.contains('open')")
await handle.shot('pack-handle-1')
let [x, y] = await down(); await handle.mouse('up', x, y); await sleep(700)
ok('a tap brings out the house only', (await away()) && (await open())); await handle.shot('pack-handle-2')
await sleep(4300); ok('left alone, it goes back in', !(await open()))
;[x, y] = await down(); await sleep(400); for (let i = 1; i <= 5; i++) { await handle.mouse('move', x - i * 8, y); await sleep(20) } await handle.shot('pack-handle-3'); await handle.mouse('up', x - 40, y); await sleep(700)
ok('a short pull does not go home', await away())
await sleep(4300); ;[x, y] = await down(); await sleep(400); for (let i = 1; i <= 10; i++) { await handle.mouse('move', x - i * 16, y); await sleep(20) } await handle.shot('pack-handle-4'); ok('a full pull says so', await handle.run("document.documentElement.classList.contains('ready')")); ok('and waits for you to let go', await away()); await handle.mouse('up', x - 160, y); await sleep(900)
ok('let go: home', !(await away()))
await page.run("document.querySelectorAll('.tile')[2].dispatchEvent(new MouseEvent('click', { bubbles: true }))"); await sleep(300); ok('a click the lens makes opens nothing', !(await away()))
await page.run("salon.go('youtube')"); await sleep(900); [x, y] = await down(); await handle.mouse('up', x, y); await sleep(600); const w = await handle.run('innerWidth'), h = await handle.run('innerHeight'); await handle.mouse('down', w / 2, h / 2); await handle.mouse('up', w / 2, h / 2); await sleep(900)
ok('tap, then tap the house: home', !(await away()))
ok('and the video is paused', await tv.run("document.querySelector('video').paused"))
await page.run("salon.set({ clock24: false, backdrop: 'night' })"); await sleep(700)
ok('settings are kept', JSON.parse(readFileSync(data + '/settings.json')).backdrop === 'night')
const t = Date.now(); await page.run("document.querySelectorAll('.tile')[2].getBoundingClientRect().toJSON()").then((r) => page.click(r.x + r.width / 2, r.y + r.height / 2)); await sleep(700); ok('YouTube again at once', await tv.run("location.hash.includes('watch')"), `${Date.now() - t} ms`)
await tv.run('window.close()'); await sleep(600); ok("YouTube's own exit comes home", !(await away()))
ok('no errors', !page.console.length && !handle.console.length, page.console.concat(handle.console).join(' '))
console.log(salon.log().split('\n').filter((l) => /rror|failed/i.test(l) && !/gpu|GPU/.test(l)).slice(0, 5).join('\n'))
console.log(bad ? `${bad} FAILED` : 'packaged: ok'); await salon.stop(); process.exit(bad ? 1 : 0)
