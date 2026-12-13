// Films a short tour of the home screen: frames and their times, for ffmpeg.
import { writeFileSync, mkdirSync, rmSync } from 'node:fs'
import { start, sleep, SHOTS } from './cdp.mjs'
const dir = SHOTS + '/film'; mkdirSync(dir, { recursive: true })
const salon = await start('1920x1080')
const page = await salon.attach((u) => u.includes('index.html'))
await page.run("salon.set({ backdrop: 'dusk' })"); await page.send('Page.reload'); await sleep(3000)
const list = []; let n = 0
page.onFrame = (p) => { const f = `${String(n++).padStart(5, '0')}.jpg`; writeFileSync(`${dir}/${f}`, Buffer.from(p.data, 'base64')); list.push([f, p.metadata.timestamp]); page.send('Page.screencastFrameAck', { sessionId: p.sessionId }) }
await page.send('Page.startScreencast', { format: 'jpeg', quality: 88, maxWidth: 1280, maxHeight: 720 })
const go = async (k, ms) => { await page.key(k); await sleep(ms) }
await sleep(700)
for (const k of ['ArrowRight', 'ArrowRight', 'ArrowLeft', 'ArrowLeft']) await go(k, 1250)
for (const view of ['night', 'day', 'dawn']) { await page.run(`document.querySelector('.round').click()`); await sleep(900); await page.run(`[...document.querySelectorAll('.view')].find((v) => v.textContent.trim().toLowerCase() === '${view}').click()`); await sleep(700); await go('Escape', 1300); for (const k of ['ArrowRight', 'ArrowRight', 'ArrowLeft', 'ArrowLeft']) await go(k, 620) ; await sleep(500) }
await page.send('Page.stopScreencast')
writeFileSync(dir + '/list.txt', list.map(([f, t], i) => `file '${f}'\nduration ${Math.max(0.001, (list[i + 1]?.[1] ?? t + 0.5) - t).toFixed(4)}`).join('\n'))
console.log(n, 'frames', (list.at(-1)[1] - list[0][1]).toFixed(1), 's'); await salon.stop(); process.exit()
