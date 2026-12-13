import { start, sleep } from './cdp.mjs'
for (const size of ['1920x1080', '800x480']) {
  const salon = await start(size)
  const page = await salon.attach((u) => u.includes('index.html'))
  await sleep(2500)
  const tag = size.split('x')[1]
  for (const view of ['night', 'dusk', 'day', 'dawn']) {
    await page.run(`salon.set({ backdrop: '${view}' })`)
    await page.send('Page.reload')
    await sleep(2600)
    await page.shot(`${tag}-${view}`)
  }
  await page.key('ArrowRight'); await sleep(60); await page.shot(`${tag}-travel`); await sleep(900); await page.shot(`${tag}-steam`)
  await page.key('ArrowUp'); await sleep(700); await page.shot(`${tag}-corner`)
  await page.key('Enter'); await sleep(900); await page.shot(`${tag}-settings`)
  console.log(size, page.console, salon.log().split('\n').filter((l) => /error|salon/i.test(l)).slice(0, 8))
  await salon.stop()
}
