// Windows really calls fingers.js, and what it sends is accepted. Moves nothing: the pointer is sent to
// where it already is (a movement of zero would be dropped by Windows before anybody hears it).
import { createRequire } from 'node:module'
const f = createRequire(import.meta.url)('../electron/fingers.js')
let bad = 0
const ok = (what, yes, more = '') => { if (!yes) bad++; console.log(yes ? 'ok  ' : 'FAIL', what, more) }
const sleep = (ms) => new Promise((done) => setTimeout(done, ms))
ok('sizes', f.koffi.sizeof(f.INPUT) === 40 && f.koffi.sizeof(f.TOUCH) === 144 && f.koffi.offsetof(f.TOUCH, 'touchFlags') === 96, f.koffi.offsetof(f.TOUCH, 'touchFlags')); ok('the text cursor is known', Number(f.IBEAM) > 0)
ok('a window is found under a point', Number(f.GetAncestor(f.WindowFromPoint({ x: 5, y: 5 }), 2)) > 0)
f.aim({ hwnd: 1, width: 1920, height: 1080 }); await sleep(150); ok('listening', f.hooked())
const before = f.count()
const user32 = f.koffi.load('user32.dll'), at = {}
user32.func('bool __stdcall GetCursorPos(_Out_ POINT *p)')(at); const metric = user32.func('int __stdcall GetSystemMetrics(int i)')
const sent = f.send([f.item(0x8001, { dwExtraInfo: 7, dx: Math.ceil((at.x * 65536) / metric(0)), dy: Math.ceil((at.y * 65536) / metric(1)) })]); await sleep(150)
ok('Windows took it', sent === 1, sent); ok('and it was heard', f.count() > before, f.count() - before)
// A finger above the glass, which presses nothing, and away again.
const above = [0, 1, 2].map(() => f.touch('hover', { x: 900, y: 500 })); ok('Windows takes a touch', above.every(Boolean) && f.touch('gone', { x: 900, y: 500 }), above.join())
f.aim({ hwnd: 0, width: 1920, height: 1080 }); await sleep(250); ok('no longer listening', !f.hooked())
console.log(bad ? `${bad} FAILED` : 'hook: ok'); process.exit(bad ? 1 : 0)
