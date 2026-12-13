// The real pages of Stremio and YouTube under a flick that came through a bumpy network.
import { createRequire } from 'node:module'
import path from 'node:path'
import { mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { start, sleep } from './cdp.mjs'
const { Finger } = createRequire(import.meta.url)('../electron/finger.js')
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
async function play(page, events, bunch) {
  const points = (at) => [{ x: at.x, y: at.y, id: 0 }]
  const f = new Finger({ touch: (w, at) => page.send('Input.dispatchTouchEvent', { type: { down: 'touchStart', move: 'touchMove', up: 'touchEnd' }[w], touchPoints: w === 'up' ? [] : points(at) }), click: () => page.click(events[0][2], events[0][3]) })
  f.setup({})
  const t0 = performance.now(), late = events.map(([t, ...e]) => [bunch ? Math.ceil(t / bunch) * bunch : t, ...e])
  while (late.length || f.busy) {
    const now = performance.now()
    while (late.length && late[0][0] <= now - t0) { const [, what, x, y] = late.shift(); what === 'up' ? f.up(now) : f[what](x, y, now) }
    f.tick(now); await sleep(6)
  }
}
const swipe = (x0, y0, x1, y1, ms) => { const n = Math.round(ms / 16); return [[0, 'move', x0, y0], [2, 'down', x0, y0], ...Array.from({ length: n }, (_, i) => [2 + ((i + 1) * ms) / n, 'move', x0 + ((x1 - x0) * (i + 1)) / n, y0 + ((y1 - y0) * (i + 1)) / n]), [4 + ms, 'up']] }
const WATCH = `(async () => { const at = () => [...document.querySelectorAll('*')].filter((e) => e.scrollHeight > e.clientHeight + 40 || e.scrollWidth > e.clientWidth + 40); const els = at(); const was = els.map((e) => [e.scrollTop, e.scrollLeft]); window.__go = []; const t0 = performance.now();
  await new Promise((done) => { const f = () => { __go.push([performance.now() - t0, ...els.map((e, i) => Math.abs(e.scrollTop - was[i][0]) + Math.abs(e.scrollLeft - was[i][1]))]); performance.now() - t0 < 3500 ? requestAnimationFrame(f) : done() }; f() })
  const best = els.map((e, i) => __go.at(-1)[i + 1]); const i = best.indexOf(Math.max(...best)); return JSON.stringify({ n: els.length, who: els[i] && (els[i].className + '').slice(0, 50), y: els[i]?.scrollTop, x: els[i]?.scrollLeft, path: __go.map((g) => [Math.round(g[0]), Math.round(g[i + 1] ?? 0)]) }) })()`
async function flick(page, name, events, bunch) {
  const watching = page.run(WATCH); await sleep(150); await play(page, events, bunch)
  const r = JSON.parse(await watching), moving = r.path.map((p, i, a) => (i ? [p[0], p[1] - a[i - 1][1], p[0] - a[i - 1][0]] : [0, 0, 1])), first = moving.findIndex((m) => m[1]), last = moving.findLastIndex((m) => m[1]), run = moving.slice(first, last + 1)
  const total = r.path.at(-1)[1], gaps = run.filter((m, i) => !m[1] && i < run.length * 0.6).length, back = run.filter((m) => m[1] < -1).length
  ok(name, total > 300 && gaps <= Math.max(3, run.length * 0.05) && !back, `${total} px in ${run.at(-1)?.[0] - run[0]?.[0]} ms, frames ${run.length}, stalled ${gaps}, back ${back}, on "${r.who}" of ${r.n}`)
  return r
}
// A tap right after a flick stops the page; a later one opens what lies under the finger, where it lies.
const tap = (x, y) => [[0, 'move', x, y], [2, 'down', x, y], [70, 'up']]
async function tapAfter(page, name, what, where) {
  const was = await page.run(where); await sleep(3300)
  const seen = JSON.parse(await page.run(`JSON.stringify([...document.querySelectorAll('${what}')].map((e) => { const r = e.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2, w: r.width, text: e.innerText.slice(0, 40).replace(/\\n/g, ' '), href: e.href ?? '' } }).filter((e) => e.w > 60 && e.x > 400 && e.x < 1700 && e.y > 250 && e.y < 850))`))
  const at = seen[Math.floor(seen.length / 2)]; if (!at) return ok(`${name}: something to tap`, false)
  await page.mouse('move', at.x, at.y, 0); await sleep(700)
  const top = await page.run(`(() => { const e = document.elementFromPoint(${at.x}, ${at.y})?.closest('${what}'); return e ? e.innerText.slice(0, 40).replace(/\\n/g, ' ') + '' : 'nothing' })()`)
  ok(`${name}: the page stays where it was scrolled to`, top === at.text, `"${at.text}" / "${top}"`)
  await play(page, tap(at.x, at.y), 0); await sleep(3500)
  ok(`${name}: a tap opens it`, (await page.run(where)) !== was, `${at.href.slice(-60)} -> ${(await page.run(where)).slice(-70)}`)
}
const which = process.argv[2] ?? 'both'
if (which !== 'youtube') {
  const s = await start(null, { args: [path.join(import.meta.dirname, 'page.cjs')], env: { PAGE: 'https://web.stremio.com/' } })
  const page = await s.attach((u) => u.includes('stremio'), 30); await page.send('Emulation.setTouchEmulationEnabled', { enabled: true }); await sleep(14000); await page.shot('stremio-0')
  console.log((await page.run('location.href + " " + document.body.innerText.slice(0, 200).replace(/\\n+/g, " | ")')))
  await flick(page, 'Stremio: flick up', swipe(1000, 900, 1000, 300, 260), 0); await page.shot('stremio-1')
  await flick(page, 'Stremio: again, moves in bunches of 50 ms', swipe(1000, 300, 1000, 900, 260), 50)
  await flick(page, 'Stremio: slow drag', swipe(1000, 900, 1000, 420, 900), 30); await page.shot('stremio-2')
  ok('no film was opened by it', !/detail|player/.test(await page.run('location.href')))
  await tapAfter(page, 'Stremio', 'a[href*="detail"]', 'location.href')
  await s.stop()
}
if (which !== 'stremio') {
  const data = mkdtempSync(tmpdir() + '/salon-'); writeFileSync(data + '/settings.json', JSON.stringify({ youtube: { default_guest_mode: true } }))
  const s = await start('1920x1080', { data }); const home = await s.attach((u) => u.includes('index.html')); await sleep(1500); await home.run("salon.go('youtube')")
  const tv = await s.attach((u) => u.includes('youtube.com/tv'), 30); await tv.send('Emulation.setTouchEmulationEnabled', { enabled: true }); await sleep(12000)
  // Signed out, the home page is empty: Movies, in the bar at the left, has rows.
  await tv.mouse('move', 600, 900, 0); await sleep(300); await tv.mouse('move', 78, 635, 0); await sleep(60); await tv.click(78, 635); await sleep(7000)
  console.log((await tv.run('location.hash + " " + document.body.innerText.slice(0, 160).replace(/\\n+/g, " | ")'))); await tv.shot('yt-0')
  await flick(tv, 'YouTube: sideways', swipe(1500, 420, 700, 420, 260), 0); await tv.shot('yt-3')
  await flick(tv, 'YouTube: flick up', swipe(1100, 900, 1100, 300, 260), 0); await tv.shot('yt-1')
  await flick(tv, 'YouTube: flick down, in bunches', swipe(1100, 300, 1100, 900, 260), 50); await tv.shot('yt-2')
  ok('no video was opened by it', !/watch/.test(await tv.run('location.hash')), await tv.run('location.hash'))
  await flick(tv, 'YouTube: up again', swipe(1100, 900, 1100, 500, 260), 0)
  await tapAfter(tv, 'YouTube', 'ytlr-tile-renderer', 'location.hash'); await tv.shot('yt-4')
  await s.stop()
}
console.log(bad ? `${bad} FAILED` : 'scroll: ok'); process.exit(bad ? 1 : 0)
