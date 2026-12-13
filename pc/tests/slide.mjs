// The bubble under a finger: whole at both ends, and sliding it chooses without opening.
import { start, sleep } from './cdp.mjs'
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
for (const size of ['1920x1080', '800x480']) {
  const salon = await start(size)
  const page = await salon.attach((u) => u.includes('index.html'))
  await page.run("salon.set({ backdrop: 'dusk' })"); await page.send('Page.reload'); await sleep(3200)
  const tag = size.split('x')[1]
  const at = JSON.parse(await page.run("JSON.stringify([...document.querySelectorAll('.tile')].map((t) => { const r = t.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2] }))"))
  const chosen = () => page.run("document.querySelector('[aria-checked=true] .name').textContent")
  const opening = () => page.run("document.querySelector('.stage').className.includes('opening')")
  // Held on the first and on the last: the glass at its largest.
  for (const i of [0, 2]) {
    await page.mouse('move', at[i][0] - 3, at[i][1], 0); await page.mouse('move', at[i][0], at[i][1], 0); await sleep(1500)
    ok(`${tag}: pointing chooses`, (await chosen()) === ['Stremio', 'Steam', 'YouTube'][i])
    await page.mouse('down', ...at[i]); await sleep(900); await page.shot(`${tag}-held-${i}`)
    // Pulled a little and let go: it was a slide, not a tap.
    for (let n = 1; n <= 12; n++) { await page.mouse('move', at[i][0] + (i ? -1 : 1) * n * (at[1][0] - at[0][0]) / 24, at[i][1]); await sleep(16) }
    await page.shot(`${tag}-slid-${i}`)
    for (let n = 13; n <= 24; n++) { await page.mouse('move', at[i][0] + (i ? -1 : 1) * n * (at[1][0] - at[0][0]) / 24, at[i][1]); await sleep(16) }
    await page.mouse('up', ...at[1]); await sleep(1300)
    ok(`${tag}: slid from ${i}, Steam is chosen`, (await chosen()) === 'Steam', await chosen())
    ok(`${tag}: and not opened`, !(await opening()))
  }
  // Out and back to where it began.
  await page.mouse('down', ...at[1]); for (const f of [0.2, 0.4, 0.3, 0.1, 0.06]) { await page.mouse('move', at[1][0] + f * (at[2][0] - at[1][0]), at[1][1]); await sleep(40) } await page.mouse('up', at[1][0] + 0.06 * (at[2][0] - at[1][0]), at[1][1]); await sleep(900)
  ok(`${tag}: out and back does not open`, !(await opening()), await chosen())
  // A tap still opens, a shaky one too.
  await page.run("window.__go = ''; window.addEventListener('click', () => 0)")
  await page.mouse('down', ...at[2]); await page.mouse('move', at[2][0] + 5, at[2][1] + 2); await sleep(60); await page.mouse('up', at[2][0] + 5, at[2][1] + 2); await sleep(500)
  ok(`${tag}: a shaky tap opens`, await opening()); await page.shot(`${tag}-opening`)
  ok(`${tag}: no errors`, !page.console.length, page.console.join(' '))
  await salon.stop()
}
console.log(bad ? `${bad} FAILED` : 'slide: ok'); process.exit(bad ? 1 : 0)
