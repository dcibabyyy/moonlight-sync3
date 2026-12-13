// A process of its own: it listens to the mouse while Stremio, Steam or YouTube is in front, and turns a
// finger that came through Moonlight back into a touch. The mouse on the desk is never touched: Windows
// marks what a program sent. If this process dies, Windows drops the listener and the touch with it.
const koffi = require('koffi')
const os = require('os')
const { Finger } = require('./finger')

const user32 = koffi.load('user32.dll')
const kernel32 = koffi.load('kernel32.dll')
const winmm = koffi.load('winmm.dll')
const POINT = koffi.struct('POINT', { x: 'long', y: 'long' })
const RECT = koffi.struct('RECT', { left: 'long', top: 'long', right: 'long', bottom: 'long' })
const MSG = koffi.struct('MSG', { hwnd: 'intptr_t', message: 'uint32', wParam: 'uintptr_t', lParam: 'intptr_t', time: 'uint32', pt: POINT, more: 'uint32' })
const SEEN = koffi.struct('MSLLHOOKSTRUCT', { pt: POINT, mouseData: 'uint32', flags: 'uint32', time: 'uint32', dwExtraInfo: 'uintptr_t' })
const MOUSEINPUT = koffi.struct('MOUSEINPUT', { dx: 'long', dy: 'long', mouseData: 'int32', dwFlags: 'uint32', time: 'uint32', dwExtraInfo: 'uintptr_t' })
const INPUT = koffi.struct('INPUT', { type: 'uint32', mi: MOUSEINPUT })
const CURSORINFO = koffi.struct('CURSORINFO', { cbSize: 'uint32', flags: 'uint32', hCursor: 'intptr_t', pt: POINT })
const POINTER = koffi.struct('POINTER_INFO', { // a struct of its own: it ends on 8 bytes, and what follows starts after that
  pointerType: 'uint32', pointerId: 'uint32', frameId: 'uint32', pointerFlags: 'uint32', sourceDevice: 'intptr_t', hwndTarget: 'intptr_t',
  pixel: POINT, himetric: POINT, pixelRaw: POINT, himetricRaw: POINT, dwTime: 'uint32', historyCount: 'uint32', inputData: 'int32', keyStates: 'uint32',
  performanceCount: 'uint64', buttonChange: 'int32',
})
const TOUCH = koffi.struct('POINTER_TOUCH_INFO', {
  pointer: POINTER, touchFlags: 'uint32', touchMask: 'uint32', contact: RECT, contactRaw: RECT, orientation: 'uint32', pressure: 'uint32',
})
const HookProc = koffi.proto('intptr_t __stdcall HookProc(int code, uintptr_t what, MSLLHOOKSTRUCT *seen)')

const SetWindowsHookExW = user32.func('intptr_t __stdcall SetWindowsHookExW(int id, HookProc *proc, intptr_t module, uint32 thread)')
const UnhookWindowsHookEx = user32.func('bool __stdcall UnhookWindowsHookEx(intptr_t hook)')
const CallNextHookEx = user32.func('intptr_t __stdcall CallNextHookEx(intptr_t hook, int code, uintptr_t what, MSLLHOOKSTRUCT *seen)')
const MsgWait = user32.func('uint32 __stdcall MsgWaitForMultipleObjectsEx(uint32 count, void *handles, uint32 ms, uint32 mask, uint32 flags)')
const PeekMessageW = user32.func('bool __stdcall PeekMessageW(_Out_ MSG *msg, intptr_t hwnd, uint32 min, uint32 max, uint32 remove)')
const SendInput = user32.func('uint32 __stdcall SendInput(uint32 count, INPUT *inputs, int size)')
const InitializeTouchInjection = user32.func('bool __stdcall InitializeTouchInjection(uint32 most, uint32 feedback)')
const InjectTouchInput = user32.func('bool __stdcall InjectTouchInput(uint32 count, POINTER_TOUCH_INFO *contacts)')
const WindowFromPoint = user32.func('intptr_t __stdcall WindowFromPoint(POINT pt)')
const GetAncestor = user32.func('intptr_t __stdcall GetAncestor(intptr_t hwnd, uint32 which)')
const GetCursorInfo = user32.func('bool __stdcall GetCursorInfo(_Inout_ CURSORINFO *info)')
const LoadCursorW = user32.func('intptr_t __stdcall LoadCursorW(intptr_t module, intptr_t name)')
const GetModuleHandleW = kernel32.func('intptr_t __stdcall GetModuleHandleW(void *name)')
const GetLastError = kernel32.func('uint32 __stdcall GetLastError()')
const timeBeginPeriod = winmm.func('uint32 __stdcall timeBeginPeriod(uint32 ms)')
const timeEndPeriod = winmm.func('uint32 __stdcall timeEndPeriod(uint32 ms)')

const OURS = 0x53414c4f                 // marks the clicks this process sends, so that it does not answer itself
const fromTouch = (extra) => (extra & 0xffffff00n) === 0xff515700n // what Windows makes of a touch for old programs
const DOWN = 2, UP = 4
const IBEAM = Number(LoadCursorW(0, 32513))
const item = (dwFlags, more = {}) => ({ type: 0, mi: { dx: 0, dy: 0, mouseData: 0, time: 0, dwExtraInfo: OURS, dwFlags, ...more } })
const send = (items) => SendInput(items.length, items, koffi.sizeof(INPUT))

// in range, touching, and: new, moving or lifting
const FLAGS = { down: 0x10006, move: 0x20006, up: 0x40000, hover: 0x20002, gone: 0x20000 }
const none = { x: 0, y: 0 }, nowhere = { left: 0, top: 0, right: 0, bottom: 0 } // Windows refuses a touch with its raw places filled in
function touch(what, { x, y }) {
  const pt = { x: Math.round(x), y: Math.round(y) }
  const box = { left: pt.x - 4, top: pt.y - 4, right: pt.x + 4, bottom: pt.y + 4 }
  const done = InjectTouchInput(1, [{
    pointer: {
      pointerType: 2, pointerId: 0, frameId: 0, pointerFlags: FLAGS[what], sourceDevice: 0, hwndTarget: 0, pixel: pt, himetric: none, pixelRaw: none,
      himetricRaw: none, dwTime: 0, historyCount: 0, inputData: 0, keyStates: 0, performanceCount: 0, buttonChange: 0,
    },
    touchFlags: 0, touchMask: 7, contact: box, contactRaw: nowhere, orientation: 90, pressure: 512,
  }])
  if (!done) {
    const why = `touch refused: ${what} ${pt.x} ${pt.y}, error ${GetLastError()}`
    console.error(why)
    process.parentPort?.postMessage({ trouble: why })
  }
  return done
}

let target = 0
let hook = 0
let running = false
let look = 0                            // when to see whether the tap went into a text field
let count = 0
const queue = []                        // done once Windows has its answer about the event at hand

const finger = new Finger({
  touch: (what, at) => queue.push(() => touch(what, at)),
  click: () => {
    queue.push(() => send([item(DOWN), item(UP)]))
    look = Date.now() + 220
  },
})

const heard = koffi.register((code, what, seen) => {
  try {
    if (code === 0) {
      const { pt, flags, dwExtraInfo } = koffi.decode(seen, SEEN)
      count++
      if ((flags & 1) && Number(dwExtraInfo) !== OURS && !fromTouch(BigInt(dwExtraInfo))) {
        const t = performance.now(), kind = Number(what)
        if (kind === 0x200 && finger.move(pt.x, pt.y, t)) return 1
        if (kind === 0x202 && finger.up(t)) return 1
        if (kind === 0x201 && target && Number(GetAncestor(WindowFromPoint(pt), 2)) === target && finger.down(pt.x, pt.y, t)) return 1
      }
    }
  } catch (error) {
    console.error('fingers', error.message)
  }
  return CallNextHookEx(0, code, what, seen)
}, koffi.pointer(HookProc))

let exact = false
function beExact(yes) {                 // Windows' ordinary clock ticks every 16 ms: too coarse to move evenly
  if (yes !== exact) (yes ? timeBeginPeriod : timeEndPeriod)(1)
  exact = yes
}

function turn() {
  if (!target && !finger.busy) {
    UnhookWindowsHookEx(hook)
    beExact(false)
    hook = 0
    running = false
    return
  }
  beExact(finger.busy)
  MsgWait(0, null, finger.busy ? 6 : 40, 0x4ff, 4)
  while (PeekMessageW({}, 0, 0, 0, 1));
  const now = performance.now()
  if (!(now - finger.ticked < 5)) finger.tick(now)
  for (const act of queue.splice(0)) act()
  if (look && Date.now() > look) {
    look = 0
    const info = { cbSize: koffi.sizeof(CURSORINFO), flags: 0, hCursor: 0, pt: { x: 0, y: 0 } }
    GetCursorInfo(info)
    process.parentPort?.postMessage({ tapped: true, text: Number(info.hCursor) === IBEAM })
  }
  setImmediate(turn)
}

let ready = false
function aim({ hwnd, ...how }) {
  target = hwnd
  finger.setup(how)
  if (!target || running) return
  if (!ready && !(ready = InitializeTouchInjection(1, 3 /* no circles */))) return console.error('fingers: no touch', GetLastError())
  hook = Number(SetWindowsHookExW(14, heard, GetModuleHandleW(null), 0))
  if (!hook) return console.error('fingers: Windows refused')
  running = true
  process.parentPort?.postMessage({ listening: true })
  turn()
}

try { os.setPriority(os.constants.priority.PRIORITY_HIGH) } catch {}
process.parentPort?.on('message', ({ data }) => aim(data))
module.exports = { aim, send, item, touch, count: () => count, hooked: () => !!hook, INPUT, TOUCH, koffi, IBEAM, WindowFromPoint, GetAncestor }
