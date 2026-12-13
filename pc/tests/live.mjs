// THE REAL SCREEN: only with the owner's yes. The packaged app full screen, and a finger as Moonlight sends it:
// the house over every app, flicks, taps, and Stremio's keyboard. usage: live.mjs youtube,stremio,steam
import { createRequire } from 'node:module'
import { mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { execFileSync } from 'node:child_process'
import { start, sleep } from './cdp.mjs'
const require = createRequire(import.meta.url)
const f = require('../electron/fingers.js')
// Asked in a process of its own: both modules describe the same Windows types.
const ask = () => JSON.parse(execFileSync(process.execPath, ['-e', "const w = require('./electron/win32.js'), h = w.foreground(); console.log(JSON.stringify({ program: w.programOf(h), title: w.titleOf(h), full: w.isFullScreen(h) }))"], { cwd: new URL('..', import.meta.url), encoding: 'utf8' }))
const metric = f.koffi.load('user32.dll').func('int __stdcall GetSystemMetrics(int i)'), W = metric(0), H = metric(1)
let bad = 0
// A fingerprint of the middle of the screen: only says whether the picture changed.
const look = (name = '') => execFileSync('powershell', ['-NoProfile', '-Command', `Add-Type -AssemblyName System.Drawing; $b = New-Object Drawing.Bitmap 1920,1080; [Drawing.Graphics]::FromImage($b).CopyFromScreen(0,0,0,0,$b.Size); $m = New-Object IO.MemoryStream; $b.Save($m, 'Bmp'); if ('${name}') { $b.Save('${process.env.SHOTS}\\${name}.png') }; [BitConverter]::ToString([Security.Cryptography.MD5]::Create().ComputeHash($m.ToArray()))`], { encoding: 'utf8' }).trim()
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
const at = (x, y) => f.send([f.item(0x8001, { dwExtraInfo: 7, dx: Math.ceil((x * 65536) / W), dy: Math.ceil((y * 65536) / H) })])
const button = (flag) => f.send([f.item(flag, { dwExtraInfo: 7 })])
const tap = async (x, y) => { at(x, y); button(2); await sleep(70); button(4) }
const flick = async (x0, y0, x1, y1, ms = 260) => { at(x0, y0); button(2); const n = Math.round(ms / 16); for (let i = 1; i <= n; i++) { await sleep(16); at(x0 + ((x1 - x0) * i) / n, y0 + ((y1 - y0) * i) / n) } button(4) }
const data = mkdtempSync(tmpdir() + '/salon-'); writeFileSync(data + '/settings.json', JSON.stringify({ youtube: { default_guest_mode: true } }))
const s = await start(null, { data })
const page = await s.attach((u) => u.includes('index.html')), handle = await s.attach((u) => u.includes('handle.html')), keys = await s.attach((u) => u.includes('keys.html')); await sleep(3500)
const away = () => page.run("document.querySelector('.stage').className.includes('opening')")
const open = () => handle.run("document.documentElement.classList.contains('open')")
const seen = (p) => p.run('document.visibilityState').then((v) => v === 'visible')
async function house(name) {
  at(W * 0.6, H * 0.6); await sleep(700); at(W * 0.8, H * 0.5); await sleep(200); at(W - 3, H * 0.5); await sleep(900)
  ok(`${name}: the pointer at the edge brings out the house`, (await open()) && (await seen(handle)), `front: ${ask().program}`)
}
async function leave(name) {
  if (!(await open())) await house(name)
  const r = await handle.run("(() => { const r = document.querySelector('#body').getBoundingClientRect(); return [screenX + r.x + r.width / 2, screenY + r.y + r.height / 2] })()")
  await tap(r[0] * devicePixel, r[1] * devicePixel); await sleep(1800)
  ok(`${name}: a tap on it leads home`, !(await away()) && ask().title === 'syncmedia', ask().title)
}
const devicePixel = await page.run('devicePixelRatio')
const tile = async (i) => { const r = await page.run(`document.querySelectorAll('.tile')[${i}].getBoundingClientRect().toJSON()`); at((r.x + r.width / 2) * devicePixel - 4, (r.y + r.height / 2) * devicePixel); await sleep(700); await tap((r.x + r.width / 2) * devicePixel, (r.y + r.height / 2) * devicePixel) }
const list = (process.argv[2] ?? 'youtube,stremio,steam').split(',')
try {
  if (list.includes('youtube')) {
    await tile(2); const tv = await s.attach((u) => u.includes('youtube.com/tv'), 30); await sleep(10000)
    await house('YouTube'); at(W * 0.5, H * 0.7); await sleep(2300); ok('YouTube: it goes back in', !(await open()))
    await tap(78 * (W / 1920), 635 * (H / 1080)); await sleep(6000)
    const most = () => tv.run("Math.max(0, ...[...document.querySelectorAll('*')].map((e) => e.scrollTop))")
    await tv.run(`window.__got = {}; window.__line = []; const t0 = performance.now(), say = (...a) => __line.push(Math.round(performance.now() - t0) + ' ' + a.join(' '))
      for (const t of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel', 'touchstart', 'touchmove', 'touchend', 'touchcancel', 'mousedown', 'mousemove', 'wheel', 'click', 'keydown', 'blur', 'focus']) window.addEventListener(t, (e) => { const k = t + (e.pointerType ? ':' + e.pointerType : ''); __got[k] = (__got[k] ?? 0) + 1; const p = e.touches?.[0] ?? e; if (!/move/.test(k) || __got[k] % 8 === 1) say(k, Math.round(p.clientX), Math.round(p.clientY), e.defaultPrevented ? 'prevented' : '', e.cancelable ? '' : 'async') }, true)
      window.addEventListener('scroll', (e) => { const n = __got.scroll = (__got.scroll ?? 0) + 1; if (n % 10 === 1) say('scroll', e.target.className?.slice?.(0, 20), Math.round(e.target.scrollTop), Math.round(e.target.scrollLeft)) }, true); 0`)
    console.log('page:', await tv.run('location.hash'), JSON.stringify(await tv.run("[...document.querySelectorAll('*')].filter((e) => e.scrollHeight > e.clientHeight + 40).length")))
    const a = await most(); await flick(W * 0.55, H * 0.85, W * 0.55, H * 0.3); await sleep(1800); const b = await most()
    console.log('arrived:', JSON.stringify(await tv.run('window.__got')) + '\n  ' + (await tv.run('window.__line')).slice(0, 70).join('\n  ')); await tv.shot('live-yt')
    ok('YouTube: a flick scrolls and coasts', b - a > H * 0.6, `${a} -> ${b}`); ok('YouTube: and opens nothing', !/watch/.test(await tv.run('location.hash')))
    await house('YouTube'); await leave('YouTube')
  }
  if (list.includes('stremio')) {
    await tile(0); await sleep(9000); ok('Stremio is in front', /stremio/.test(ask().program), `full: ${ask().full}`)
    // Its Home page: anywhere else there may be nothing to scroll. The pictures are for the eye: they decide.
    await tap(W * 0.0225, H * 0.114); await sleep(5000); look('live-stremio-0'); await flick(W * 0.55, H * 0.85, W * 0.55, H * 0.3); await sleep(250); look('live-stremio-1'); await sleep(1800); look('live-stremio-2'); console.log('Stremio: see the three pictures')
    await flick(W * 0.55, H * 0.3, W * 0.55, H * 0.9); await sleep(1500); await flick(W * 0.55, H * 0.3, W * 0.55, H * 0.9); await sleep(3500)
    await tap(W * 0.5, H * 0.05); await sleep(1500); ok('Stremio: a tap on the search brings the keyboard', await seen(keys))
    await page.run('salon.keys(false)'); await sleep(500); await house('Stremio'); await leave('Stremio')
  }
  if (list.includes('steam')) {
    await tile(1); for (let i = 0; i < 60 && !((front) => /steamwebhelper/.test(front.program) && front.full)(ask()); i++) await sleep(1000)
    await sleep(8000); ok('Steam is in front', /steam/.test(ask().program)); await house('Steam'); await leave('Steam')
  }
} finally {
  button(4)
  console.log(s.log().split('\n').filter((l) => /finger|touch|refused/i.test(l)).join('\n'))
  await s.stop()
}
console.log(bad ? `${bad} FAILED` : 'live: ok'); process.exit(bad ? 1 : 0)
