// An app of your own in Stremio's place: tools/use-app.ps1 writes it, the first tile shows it, nothing is really opened.
import { spawnSync } from 'node:child_process'
import { mkdtempSync, readFileSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import path from 'node:path'
import { start, sleep } from './cdp.mjs'
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, yes ? '' : more) }
const data = mkdtempSync(path.join(tmpdir(), 'salon-'))
const file = path.join(data, 'settings.json')
const script = path.join(import.meta.dirname, '..', 'tools', 'use-app.ps1')
const use = (...args) => spawnSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', script, '-Data', data, ...args], { encoding: 'utf8' })
const read = () => JSON.parse(readFileSync(file, 'utf8'))
const exe = path.join(process.env.SystemRoot, 'System32', 'notepad.exe')

writeFileSync(file, JSON.stringify({ clock24: false, youtube: { volume: 40 } }))
ok('a program that is not there is refused', use('-Name', 'X', '-Path', 'C:\\no\\such.exe').status === 2 && !read().app)
const r = use('-Name', 'Écran', '-Path', exe, '-NoF11')
ok('the script writes it', r.status === 0 && read().app.path === exe && read().app.fullscreen === false, r.stdout + r.stderr)
ok('and keeps the other settings', read().clock24 === false && read().youtube.volume === 40)
const tiles = (page) => page.run("[...document.querySelectorAll('.tile .name')].map((t) => t.innerText.trim()).join()")
for (const [what, change] of [["the program's icon", {}], ['a letter when there is no picture', { path: 'C:\\no\\such.exe', icon: '' }]]) {
  writeFileSync(file, JSON.stringify({ ...read(), app: { ...read().app, ...change } }))
  const salon = await start('1280x720', { data })
  const page = await salon.attach((u) => u.includes('index.html')); await sleep(2500)
  ok('first tile, then Steam and YouTube', (await tiles(page)) === 'Écran,Steam,YouTube', await tiles(page))
  ok(what, await page.run(change.path ? "document.querySelector('.tile .mark text')?.textContent === 'É'" : "(() => { const i = document.querySelector('.tile .mark image'); return !!i && i.href.baseVal.length > 1000 && i.getBoundingClientRect().height < innerHeight / 5 })()")); await page.shot('own-' + (change.path ? 'letter' : 'icon'))
  const box = await page.run("document.querySelector('.tile').getBoundingClientRect().toJSON()")
  await page.click(box.x + box.width / 2, box.y + box.height / 2); await sleep(1200)
  await page.shot('own-opening-' + (change.path ? 'letter' : 'icon'))
  const opened = /pretended to open own/.test(salon.log())
  ok(change.path ? 'it says that it is not installed' : 'a tap opens it', change.path ? !opened && (await page.run("document.querySelector('.word')?.innerText ?? ''")).includes('not installed') : opened, salon.log().slice(-200))
  if (!change.path) {
    const handle = await salon.attach((u) => u.includes('handle.html'))
    const [w, h] = await handle.run('[innerWidth, innerHeight]'); await handle.mouse('move', w - 12, h / 2, 0); await sleep(700)
    ok('it gets the keyboard button', await handle.run("document.documentElement.classList.contains('typing')"))
  }
  ok('no errors', !page.console.length, page.console.join(' ')); await salon.stop()
}
ok('and back to Stremio', use('-Stremio').status === 0 && read().app === null)
const salon = await start('1280x720', { data }); const page = await salon.attach((u) => u.includes('index.html')); await sleep(2500)
ok('which is there again', (await tiles(page)) === 'Stremio,Steam,YouTube', await tiles(page)); await salon.stop()
console.log(bad ? `${bad} FAILED` : 'own: ok'); process.exit(bad ? 1 : 0)
