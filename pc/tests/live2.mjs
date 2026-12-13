// THE REAL SCREEN, with the owner's yes: what live.mjs leaves out. usage: live2.mjs youtube,steam,game
import { createRequire } from 'node:module'
import { mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { execFileSync, spawn } from 'node:child_process'
import { start, sleep } from './cdp.mjs'
const require = createRequire(import.meta.url)
const f = require('../electron/fingers.js')
const ask = () => JSON.parse(execFileSync(process.execPath, ['-e', "const w = require('./electron/win32.js'), h = w.foreground(); console.log(JSON.stringify({ program: w.programOf(h), title: w.titleOf(h), full: w.isFullScreen(h) }))"], { cwd: new URL('..', import.meta.url), encoding: 'utf8' }))
const shown = (width) => Number(execFileSync(process.execPath, ['-e', `const k = require('koffi'), w = require('./electron/win32.js'), u = k.load('user32.dll'), V = u.func('bool __stdcall IsWindowVisible(intptr_t h)'); const P = k.proto('bool __stdcall Each2(intptr_t h, intptr_t l)'); let n = 0; u.func('bool __stdcall EnumWindows(Each2 *c, intptr_t l)')((h) => { if (V(h) && w.programOf(h) === 'salon.exe' && w.titleOf(h) === 'syncmedia' && !(() => { const r = {}; k.load('user32.dll').func('bool __stdcall GetWindowRect(intptr_t h, _Out_ RECT *r)')(h, r); return r.right - r.left > 1500 && r.bottom - r.top > 900 })()) n++; return true }, 0); console.log(n)`], { cwd: new URL('..', import.meta.url), encoding: 'utf8' })) > 0
const metric = f.koffi.load('user32.dll').func('int __stdcall GetSystemMetrics(int i)'), W = metric(0), H = metric(1)
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
const look = (name) => execFileSync('powershell', ['-NoProfile', '-Command', `Add-Type -AssemblyName System.Drawing; $b = New-Object Drawing.Bitmap ${W},${H}; [Drawing.Graphics]::FromImage($b).CopyFromScreen(0,0,0,0,$b.Size); $b.Save('${process.env.SHOTS}\\live-${name}.png')`])
const at = (x, y) => f.send([f.item(0x8001, { dwExtraInfo: 7, dx: Math.ceil((x * 65536) / W), dy: Math.ceil((y * 65536) / H) })])
const button = (flag) => f.send([f.item(flag, { dwExtraInfo: 7 })])
const tap = async (x, y) => { at(x, y); button(2); await sleep(70); button(4) }
const flick = async (x0, y0, x1, y1, ms = 260) => { at(x0, y0); button(2); const n = Math.round(ms / 16); for (let i = 1; i <= n; i++) { await sleep(16); at(x0 + ((x1 - x0) * i) / n, y0 + ((y1 - y0) * i) / n) } button(4) }
const data = mkdtempSync(tmpdir() + '/salon-'); writeFileSync(data + '/settings.json', JSON.stringify({ youtube: { default_guest_mode: true } }))
const s = await start(null, { data })
const page = await s.attach((u) => u.includes('index.html')), handle = await s.attach((u) => u.includes('handle.html')); await sleep(3500)
const ratio = await page.run('devicePixelRatio')
const away = () => page.run("document.querySelector('.stage').className.includes('opening')")
const open = () => handle.run("document.documentElement.classList.contains('open')")
const tile = async (i) => { const r = await page.run(`document.querySelectorAll('.tile')[${i}].getBoundingClientRect().toJSON()`); at((r.x + r.width / 2) * ratio - 4, (r.y + r.height / 2) * ratio); await sleep(700); await tap((r.x + r.width / 2) * ratio, (r.y + r.height / 2) * ratio) }
const edge = async () => { at(W * 0.6, H * 0.6); await sleep(700); at(W * 0.8, H * 0.5); await sleep(200); at(W - 3, H * 0.5); await sleep(900); return open() }
const house = async () => { const r = await handle.run("(() => { const r = document.querySelector('#body').getBoundingClientRect(); return [screenX + r.x + r.width / 2, screenY + r.y + r.height / 2] })()"); await tap(r[0] * ratio, r[1] * ratio); await sleep(2000) }
const steamReady = async () => { for (let i = 0; i < 70; i++) { const a = ask(); if (/steamwebhelper/.test(a.program) && a.full) break; await sleep(1000) } await sleep(12000) }
const list = process.argv[2].split(',')
let game
try {
  if (list.includes('youtube')) {
    await tile(2); const tv = await s.attach((u) => u.includes('youtube.com/tv'), 30); await sleep(10000)
    await tap(W * 0.041, H * 0.588); await sleep(6000)
    const left = () => tv.run("Math.max(0, ...[...document.querySelectorAll('*')].map((e) => e.scrollLeft))"), top = () => tv.run("Math.max(0, ...[...document.querySelectorAll('*')].map((e) => e.scrollTop))")
    const row = () => tv.run("(() => { const l = [...document.querySelectorAll('yt-virtual-list')].find((e) => e.clientWidth > 900 && e.clientHeight < 800 && e.clientHeight > 100), v = l?.__instance; return l ? [Math.round(l.scrollLeft), l.firstElementChild.children.length, 'asleep ' + v?.Ga?.isSuspended?.(), 'mode ' + v?.F?.Ln, 'at item ' + v?.state?.Xf, 'of ' + v?.props?.items?.length, 'focus ' + document.hasFocus()].join(', ') : 'no row' })()")
    const l = await left(); console.log('   row:', await row())
    for (let i = 0; i < 5; i++) { await flick(W * 0.8, H * 0.4, W * 0.35, H * 0.41); await sleep(1500); console.log('   row:', await row()) }
    const far = await left(); ok('YouTube: a row slides sideways and keeps loading', far - l > W, `${l} -> ${far}`); await tv.shot('live-row')
    for (let i = 0; i < 6; i++) { await flick(W * 0.35, H * 0.4, W * 0.8, H * 0.41); await sleep(700) } await sleep(800); ok('YouTube: and back to the start', (await left()) < 20, await row())
    await tv.run(`window.__line = []; const t0 = performance.now(), n = {}; const say = (k, ...a) => { n[k] = (n[k] ?? 0) + 1; if (!/move|scroll/.test(k) || n[k] % 12 === 1) __line.push(Math.round(performance.now() - t0) + ' ' + k + ' ' + a.join(' ')) }
      for (const t of ['pointerdown', 'pointermove', 'pointercancel', 'touchstart', 'touchmove', 'touchend', 'mousedown', 'click', 'keydown']) window.addEventListener(t, (e) => { const p = e.touches?.[0] ?? e; say(t + ':' + (e.pointerType ?? ''), Math.round(p.clientX), Math.round(p.clientY), e.target.className?.slice?.(0, 24), document.documentElement.classList.contains('vt-touch-input')) }, true)
      window.addEventListener('scroll', (e) => say('scroll', e.target.className?.slice?.(0, 24), Math.round(e.target.scrollTop), Math.round(e.target.scrollLeft)), true); 0`)
    await tv.shot('live-yt-a'); await flick(W * 0.55, H * 0.85, W * 0.55, H * 0.3); await sleep(350); await tap(W * 0.5, H * 0.5); await sleep(150); const a = await top(); await sleep(900); const b = await top()
    console.log('  ' + (await tv.run('window.__line')).slice(0, 60).join('\n  ')); await tv.shot('live-yt-b')
    ok('YouTube: a tap stops a coasting page', Math.abs(a - b) < 8, `${a} / ${b}`); ok('YouTube: and opens nothing', !/watch/.test(await tv.run('location.hash')))
    await flick(W * 0.55, H * 0.8, W * 0.55, H * 0.5, 900); await sleep(4200); const before = await tv.run('location.hash'); await tap(W * 0.5, H * 0.4); await sleep(4000); ok('YouTube: a later tap opens what is under it', before !== (await tv.run('location.hash')), (await tv.run('location.hash')).slice(0, 40)); await look('yt-watch')
    if (!(await open())) await edge()
    await flick(W - 12, H * 0.5, W * 0.75, H * 0.5, 500); await sleep(1800); ok('the grip pulled out leads home', !(await away()))
  }
  if (list.includes('steam') || list.includes('game')) {
    await tile(1); await steamReady(); ok('Steam is in front', /steam/.test(ask().program))
    if (list.includes('steam')) {
      look('steam-0'); await flick(W * 0.5, H * 0.85, W * 0.5, H * 0.3); await sleep(250); look('steam-1'); await sleep(1800); look('steam-2')
      await flick(W * 0.5, H * 0.66, W * 0.5, H * 0.92); await sleep(1800); look('steam-3')
      await flick(W * 0.8, H * 0.45, W * 0.3, H * 0.45); await sleep(1800); look('steam-4')
    }
    if (list.includes('game')) for (const HIDE of ['1', '']) {
      game = spawn(require('electron'), [new URL('game.cjs', import.meta.url).pathname.slice(1)], { env: { ...process.env, HIDE, SALON_DATA: mkdtempSync(tmpdir() + '/game-') }, stdio: 'ignore' }); await sleep(4000); await tap(W / 2, H / 2); await sleep(1200)
      const front = ask(); ok('a "game" is in front', front.program === 'electron.exe' && front.full, JSON.stringify(front))
      await sleep(4500); ok('no grip over it', !shown())
      const out = await edge()
      if (HIDE) ok('pointer hidden: the house stays away', !out && !shown())
      else { ok('the pointer at the edge brings the house over it', out && shown()); look('game'); await house(); ok('a tap leads home, the game goes on', !(await away()) && ask().title === 'syncmedia' && game.exitCode === null, ask().title) }
      game.kill(); await sleep(1500)
    }
    if (await away()) { await edge(); await house() }
  }
} finally {
  button(4); game?.kill()
  console.log(s.log().split('\n').filter((l) => /touch refused|rror/i.test(l) && !/gpu/i.test(l)).slice(0, 6).join('\n'))
  await s.stop()
}
console.log(bad ? `${bad} FAILED` : 'live2: ok'); process.exit(bad ? 1 : 0)
