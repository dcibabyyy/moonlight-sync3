// On the real screen: opens Stremio and Steam, checks what is in front, comes home.
import { execFileSync } from 'node:child_process'
import { start, sleep } from './cdp.mjs'
const where = () => execFileSync(process.execPath, ['tests/where.js'], { encoding: 'utf8' }).trim()
const salon = await start('')
const page = await salon.attach((u) => u.includes('index.html'))
await sleep(3500); console.log('home   ', where())
for (const id of (process.env.APPS ?? 'stremio,steam').split(',')) {
  const t = Date.now()
  await page.run(`salon.go('${id}')`)
  for (let i = 0; i < 200 && !salon.log().includes('opened ' + id); i++) await sleep(200)
  console.log(id, 'in front after', Date.now() - t, 'ms', where())
  await sleep(id === 'stremio' ? 9000 : 5000); console.log('   then', where())
  await page.run('salon.home()'); await sleep(2500); console.log('   home', where())
  if (id === 'stremio') { const t2 = Date.now(); await page.run(`salon.go('${id}')`); await sleep(1500); console.log('   again', where()); await page.run('salon.home()'); await sleep(1500); console.log('   home', where()) }
}
console.log(salon.log().split('\n').filter((l) => l && !/DevTools|gpu|GPU/.test(l)).join('\n'), page.console)
await salon.stop(); process.exit()
