// THE REAL SCREEN, with the owner's yes: YouTube from search to video with a finger. Pictures decide.
import { createRequire } from 'node:module'
import { mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { start, sleep } from './cdp.mjs'
const f = createRequire(import.meta.url)('../electron/fingers.js')
const metric = f.koffi.load('user32.dll').func('int __stdcall GetSystemMetrics(int i)'), W = metric(0), H = metric(1)
const at = (x, y) => f.send([f.item(0x8001, { dwExtraInfo: 7, dx: Math.ceil((x * 65536) / W), dy: Math.ceil((y * 65536) / H) })])
const button = (flag) => f.send([f.item(flag, { dwExtraInfo: 7 })])
const tap = async (x, y) => { at(x, y); button(2); await sleep(70); button(4) }
const flick = async (x0, y0, x1, y1, ms = 260) => { at(x0, y0); button(2); const n = Math.round(ms / 16); for (let i = 1; i <= n; i++) { await sleep(16); at(x0 + ((x1 - x0) * i) / n, y0 + ((y1 - y0) * i) / n) } button(4) }
const data = mkdtempSync(tmpdir() + '/salon-'); writeFileSync(data + '/settings.json', JSON.stringify({ youtube: { default_guest_mode: true } }))
const s = await start(null, { data }); const page = await s.attach((u) => u.includes('index.html')); await sleep(3500)
try {
  const r = await page.run("document.querySelectorAll('.tile')[2].getBoundingClientRect().toJSON()"); at(r.x + 50, r.y + 50); await sleep(700); await tap(r.x + r.width / 2, r.y + r.height / 2)
  const tv = await s.attach((u) => u.includes('youtube.com/tv'), 30); await sleep(9000)
  const where = () => tv.run('location.hash'), top = () => tv.run("Math.max(0, ...[...document.querySelectorAll('*')].map((e) => e.scrollTop))")
  const video = () => tv.run("(() => { const v = document.querySelector('video'); return v ? [Math.round(v.currentTime * 10) / 10, v.paused ? 'paused' : 'playing', v.videoWidth].join(' ') : 'none' })()")
  const find = (text) => tv.run(`(() => { const all = [...document.querySelectorAll('*')].filter((e) => e.children.length < 3 && (e.innerText ?? '').trim().toLowerCase() === ${JSON.stringify(text)}).map((e) => e.getBoundingClientRect()).filter((r) => r.width > 5 && r.y > 0 && r.y < innerHeight); const r = all.at(-1); return r ? [r.x + r.width / 2, r.y + r.height / 2] : null })()`)
  const step = async (name) => { console.log(name, '|', await where(), '| scroll', Math.round(await top()), '| video', await video()); await tv.shot('y-' + name) }
  if (process.argv[2] === 'player') {
    await page.run("salon.go('youtube', 'aqz-KE-bpKQ')"); await sleep(9000); await step('1-plays')
    await tap(W / 2, H * 0.4); await sleep(1200); await step('2-tap'); await tap(W / 2, H * 0.4); await sleep(1200); await step('3-tap'); await sleep(6000); await step('4-later')
    await flick(W * 0.5, H * 0.85, W * 0.5, H * 0.4); await sleep(1500); await step('5-up'); await flick(W * 0.5, H * 0.4, W * 0.5, H * 0.85); await sleep(1500); await step('6-down')
    await sleep(6000); await tap(W / 2, H * 0.4); await sleep(900); const bar = await tv.run("(() => { const e = document.querySelector('ytlr-progress-bar, [class*=progress-bar]'); const r = e?.getBoundingClientRect(); return r ? [r.x, r.y, r.width, r.height].map(Math.round) : null })()"); console.log('bar', bar)
    if (bar) { await tap(bar[0] + bar[2] * 0.5, bar[1] + bar[3] / 2); await sleep(3000) } await step('7-half')
  } else if (process.argv[2] === 'guest') {
    let plays = 0; const ids = process.argv[3].split(',')
    for (const id of ids) { await page.run(`salon.go('youtube', '${id}')`); await sleep(9000); const v = await video(); if (/playing/.test(v)) plays++; console.log(id, v) } console.log('plays', plays, 'of', ids.length)
  } else {
  await tap(560, 102); await sleep(3500); await step('1-search')
  for (const k of 'lofi') { const p = await find(k); console.log('key', k, p); if (p) await tap(...p); await sleep(500) } await sleep(2500); await step('2-typed')
  const go = (await find('search')) ?? null; console.log('search key', go); if (go) await tap(...go); await sleep(5000); await step('3-results')
  await flick(W * 0.55, H * 0.85, W * 0.55, H * 0.35); await sleep(2000); await step('4-flicked'); await flick(W * 0.55, H * 0.35, W * 0.55, H * 0.85); await sleep(4000); await step('5-back')
  const tile = await tv.run("(() => { const r = [...document.querySelectorAll('ytlr-tile-renderer, ytlr-video-renderer')].map((e) => e.getBoundingClientRect()).find((r) => r.y > 80 && r.y + r.height / 2 < innerHeight && r.x > 100); return r ? [r.x + r.width / 2, r.y + r.height / 2] : null })()"); console.log('tile', tile)
  if (tile) await tap(...tile); await sleep(12000); await step('6-video')
  await tap(W / 2, H / 2); await sleep(1500); await step('7-tapped'); await tap(W / 2, H / 2); await sleep(1500); await step('8-tapped-again'); await sleep(6000); await step('9-later')
  await flick(W * 0.5, H * 0.85, W * 0.5, H * 0.4); await sleep(1500); await step('10-flick-in-video')
  }
} finally { button(4); await s.stop() }
process.exit()
