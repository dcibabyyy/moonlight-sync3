import { start, sleep } from './cdp.mjs'
const salon = await start('1280x720')
const page = await salon.attach((u) => u.includes('index.html'))
await sleep(1200)
const t0 = Date.now()
await page.run("salon.go('youtube')")
const tv = await salon.attach((u) => u.includes('youtube.com/tv'), 30)
while (!(await tv.run('document.body.innerText').catch(() => ''))?.includes('Get started')) await sleep(100)
console.log('shown after', Date.now() - t0)
const look = async (n) => { await sleep(2500); await tv.shot('step-' + n); console.log(n, (await tv.run('location.hash')), (await tv.run('document.body.innerText')).slice(0, 260).replace(/\n+/g, ' | ')) }
await look(0)
for (const [i, k] of ['Enter', 'ArrowDown', 'ArrowDown', 'ArrowDown', 'Enter'].entries()) { await tv.key(k); await look(`${i + 1}-${k}`) }
await salon.stop()
