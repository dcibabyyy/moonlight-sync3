// SALON_ADS=1 switches the ad blocking off: the same run must then show ads, or it proves nothing.
import { start, sleep } from './cdp.mjs'
import { mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
const data = mkdtempSync(tmpdir() + '/salon-')
writeFileSync(data + '/settings.json', JSON.stringify({ youtube: { default_guest_mode: true } }))
const salon = await start(process.argv[2] ?? '1280x720', { data })
const page = await salon.attach((u) => u.includes('index.html'))
await sleep(1500)
const t0 = Date.now()
await page.run("salon.go('youtube')")
const tv = await salon.attach((u) => u.includes('youtube.com/tv'), 30)
while (!((await tv.run('document.body.innerText').catch(() => ''))?.length > 20)) await sleep(100)
console.log('shown after', Date.now() - t0, 'ms')
await sleep(7000)
console.log((await tv.run('document.body.innerText')).slice(0, 400).replace(/\n+/g, ' | '))
console.log('node leaked to the page:', await tv.run("typeof require + ' ' + typeof process"))
// Count what would have been ads in what YouTube sends, and what is left for the player.
let total = { sent: 0, left: 0 }
const COUNT = `window.__ads = { sent: 0, left: 0 }; (() => { const parse = JSON.parse; JSON.parse = function (text, ...r) { const raw = typeof text === 'string' && /"(adPlacements|adSlots|playerAds)":\\[\\{/.test(text); const v = parse.call(this, text, ...r); if (raw) { window.__ads.sent++; if (v?.adPlacements?.length || v?.adSlots?.length) window.__ads.left++ } return v } })()`
for (const id of (process.env.VIDEOS ?? 'aqz-KE-bpKQ,LXb3EKWsInQ,jNQXAC9IVRw,9bZkp7q19f0').split(',')) {
  await tv.run(COUNT)
  await page.run(`salon.go('youtube', '${id}')`)
  const seen = []
  for (let i = 0; i < 16; i++) {
    await sleep(1000)
    seen.push(await tv.run(`(() => { const v = document.querySelector('video'); return v ? [Math.round(v.currentTime * 10) / 10, Math.round(v.duration), v.paused ? 'paused' : 'playing', v.videoWidth + 'x' + v.videoHeight, !!document.querySelector('.ad-showing, ytlr-ad-info-renderer, ytlr-skip-button-renderer')].join(' ') : 'no video' })()`))
  }
  console.log(id, seen[2], '|', seen[6], '|', seen[15])
  await tv.shot('yt-' + id)
  const n = await tv.run('window.__ads')
  total = { sent: total.sent + (n?.sent ?? 0), left: total.left + (n?.left ?? 0) }
}
console.log('answers with ads in them:', JSON.stringify(total))
await page.run('salon.home()')
await sleep(800)
const at = await tv.run("document.querySelector('video')?.currentTime"); await sleep(1200)
console.log('paused at home:', at === (await tv.run("document.querySelector('video')?.currentTime")))
console.log('errors:', [...new Set(page.console)].slice(0, 5), [...new Set(tv.console)].slice(0, 6))
console.log(salon.log().split('\n').filter((l) => l && !/DevTools|GPU|gpu/.test(l)).slice(0, 8).join('\n'))
await salon.stop()
process.exit()
