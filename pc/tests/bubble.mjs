import { start, sleep } from './cdp.mjs'
const salon = await start('1920x1080')
const page = await salon.attach((u) => u.includes('index.html'))
for (const view of ['dawn', 'night']) {
  await page.run(`salon.set({ backdrop: '${view}' })`); await page.send('Page.reload'); await sleep(3200)
  await page.shot(`bubble-${view}-0`)
  // One trip, photographed at several moments of its landing.
  for (const [i, ms] of [60, 160, 260, 380, 520].entries()) { await page.key('ArrowRight'); await sleep(ms); await page.shot(`bubble-${view}-${i + 1}`); await sleep(1300); await page.key('ArrowLeft'); await sleep(1500) }
  await page.key('ArrowRight'); await sleep(2200); await page.shot(`bubble-${view}-6`)
}
await page.run(`window.__f = []; let t = performance.now(); (function f(n) { window.__f.push(n - t); t = n; requestAnimationFrame(f) })(t)`)
await sleep(300); await page.run('window.__f.length = 0'); await page.key('ArrowRight'); await sleep(900)
const f = (await page.run('window.__f')).sort((a, b) => a - b)
console.log('frames while moving', f.length, 'median', f[f.length >> 1].toFixed(1), 'ms, worst', f.at(-1).toFixed(1), page.console)
await salon.stop(); process.exit()
