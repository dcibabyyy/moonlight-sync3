// What a finger through Moonlight becomes, without Windows.
import { createRequire } from 'node:module'
const { Finger } = createRequire(import.meta.url)('../electron/finger.js')
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
// `events`: [ms, what, x, y]. Moves held up by the network arrive together.
function run(events, { bunch = 0, setup = {} } = {}) {
  const did = [], eaten = []
  let now = 0
  const f = new Finger({ touch: (w, at) => did.push([now, w, at.x, at.y]), click: () => did.push([now, 'click']) })
  f.setup(setup)
  const late = events.map(([t, ...e]) => [bunch ? Math.ceil(t / bunch) * bunch : t, ...e])
  const end = late.at(-1)[0] + 400
  for (now = 0; now <= end; now++) {
    while (late.length && late[0][0] <= now) { const [, what, x, y] = late.shift(); eaten.push(what === 'up' ? f.up(now) : f[what](x, y, now)) }
    if (now % 7 === 0) f.tick(now)
  }
  return { did, eaten, f, kinds: did.map((d) => d[1]) }
}
const swipe = (x0, y0, x1, y1, ms, start = 0, hold = 0) => [[start, 'move', x0, y0], [start + 2, 'down', x0, y0], ...Array.from({ length: Math.round(ms / 16) }, (_, i, n = Math.round(ms / 16)) => [start + 2 + ((i + 1) * ms) / n, 'move', x0 + ((x1 - x0) * (i + 1)) / n, y0 + ((y1 - y0) * (i + 1)) / n]), [start + 4 + ms + hold, 'up']]
const speeds = (did, from = 0, to = 1e9) => did.filter((d) => d[0] >= from && d[0] <= to).map((d, i, a) => i && (d[3] - a[i - 1][3]) / Math.max(1, d[0] - a[i - 1][0])).slice(1)

let r = run([[0, 'move', 500, 500], [1, 'down', 500, 500], [90, 'up']]); ok('a tap is one click, no touch', r.kinds.join() === 'click'); ok('and the real press is kept back', r.eaten.join() === 'false,true,true')
r = run([[0, 'move', 500, 500], [1, 'down', 500, 500], [40, 'move', 508, 506], [90, 'up']]); ok('a shaky tap too', r.kinds.join() === 'click')
r = run([[0, 'move', 500, 500], [1, 'down', 500, 500], [660, 'up']]); ok('a long press clicks nothing', !r.did.length)
for (const [name, bunch] of [['good network', 0], ['moves in bunches of 50 ms', 50]]) {
  r = run(swipe(900, 900, 900, 300, 300), { bunch })
  const v = speeds(r.did.slice(0, -1), 115, 300), last = speeds(r.did.slice(-8, -1))
  ok(`flick, ${name}: one touch from start to end`, r.kinds[0] === 'down' && r.kinds.at(-1) === 'up' && r.kinds.filter((k) => k !== 'move').length === 2)
  ok('  evenly: never under half the speed, never over twice', Math.max(...v) < -1 && Math.min(...v) > -4, v.map((n) => n.toFixed(1)).join(' '))
  ok("  and leaves at the finger's speed (2 px/ms)", last.every((n) => n < -1.5 && n > -2.6), last.map((n) => n.toFixed(2)).join(' '))
}
r = run(swipe(900, 900, 900, 500, 500, 0, 200)); let last = speeds(r.did.slice(-7, -1)); ok('stopped before it lifts: no coasting, exactly 1:1', last.every((n) => Math.abs(n) < 0.1) && Math.abs(r.did.at(-1)[3] - 500) < 2, r.did.at(-1)[3])
r = run([...swipe(900, 900, 900, 300, 250), ...[[700, 'move', 800, 600], [701, 'down', 800, 600], [780, 'up']]]); ok('a tap on a coasting page touches it at once, to stop it', r.kinds.filter((k) => k === 'down').length === 2 && !r.kinds.includes('click'))
r = run([...swipe(900, 900, 900, 300, 250), ...swipe(900, 900, 900, 300, 250, 270)]); ok('flick after flick', r.kinds.filter((k) => k !== 'move').join() === 'down,up,down,up')
r = run(swipe(900, 900, 900, 300, 200)); ok('the pointer stays where the finger landed', r.eaten.slice(6, -1).every((e) => e)); 
r = run([[0, 'down', 900, 900], [20, 'move', 900, 880], [40, 'move', 900, 850], [60, 'up']]); ok('trackpad mode: the pointer keeps moving', !r.eaten[2])
r = run(swipe(700, 1000, 700, 1079, 60)); ok('never off the screen', r.did.every((d) => d[1] === 'click' || (d[3] >= 0 && d[3] <= 1079)))
r = run([[0, 'up'], [5, 'move', 5, 5]]); ok('an up that never went down is left alone', r.eaten.join() === 'false,false' && !r.did.length)
console.log(bad ? `${bad} FAILED` : 'finger: ok'); process.exit(bad ? 1 : 0)
