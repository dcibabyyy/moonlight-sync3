// The few Windows calls Salon needs: find another app's window, bring it forward, press F11 in it.
const koffi = require('koffi')
const path = require('path')

const user32 = koffi.load('user32.dll')
const kernel32 = koffi.load('kernel32.dll')

const RECT = koffi.struct('RECT', { left: 'long', top: 'long', right: 'long', bottom: 'long' })
const KEYBDINPUT = koffi.struct('KEYBDINPUT', { wVk: 'uint16', wScan: 'uint16', dwFlags: 'uint32', time: 'uint32', dwExtraInfo: 'uintptr_t', pad: koffi.array('uint8', 8) })
const INPUT = koffi.struct('INPUT', { type: 'uint32', ki: KEYBDINPUT })
const LASTINPUTINFO = koffi.struct('LASTINPUTINFO', { cbSize: 'uint32', dwTime: 'uint32' })
const EnumProc = koffi.proto('bool __stdcall EnumProc(intptr_t hwnd, intptr_t lParam)')

const EnumWindows = user32.func('bool __stdcall EnumWindows(EnumProc *cb, intptr_t lParam)')
const GetWindowThreadProcessId = user32.func('uint32 __stdcall GetWindowThreadProcessId(intptr_t hwnd, _Out_ uint32 *pid)')
const IsWindowVisible = user32.func('bool __stdcall IsWindowVisible(intptr_t hwnd)')
const IsIconic = user32.func('bool __stdcall IsIconic(intptr_t hwnd)')
const GetWindowTextW = user32.func('int __stdcall GetWindowTextW(intptr_t hwnd, _Out_ uint16_t *text, int max)')
const GetForegroundWindow = user32.func('intptr_t __stdcall GetForegroundWindow()')
const SetForegroundWindow = user32.func('bool __stdcall SetForegroundWindow(intptr_t hwnd)')
const ShowWindow = user32.func('bool __stdcall ShowWindow(intptr_t hwnd, int cmd)')
const GetWindowRect = user32.func('bool __stdcall GetWindowRect(intptr_t hwnd, _Out_ RECT *rect)')
const GetSystemMetrics = user32.func('int __stdcall GetSystemMetrics(int index)')
const SendInput = user32.func('uint32 __stdcall SendInput(uint32 count, INPUT *inputs, int size)')
const AllowSetForegroundWindow = user32.func('bool __stdcall AllowSetForegroundWindow(uint32 pid)')
const GetLastInputInfo = user32.func('bool __stdcall GetLastInputInfo(_Inout_ LASTINPUTINFO *info)')
const OpenProcess = kernel32.func('intptr_t __stdcall OpenProcess(uint32 access, bool inherit, uint32 pid)')
const CloseHandle = kernel32.func('bool __stdcall CloseHandle(intptr_t handle)')
const QueryFullProcessImageNameW = kernel32.func('bool __stdcall QueryFullProcessImageNameW(intptr_t process, uint32 flags, _Out_ uint16_t *name, _Inout_ uint32 *size)')
const GetTickCount = kernel32.func('uint32 __stdcall GetTickCount()')

const utf16 = (buffer, length) => Buffer.from(buffer.buffer, buffer.byteOffset, length * 2).toString('utf16le')

function pidOf(hwnd) {
  const pid = [0]
  GetWindowThreadProcessId(hwnd, pid)
  return pid[0]
}

/** The lowercase file name of the program a window belongs to, or ''. */
function programOf(hwnd) {
  if (!hwnd) return ''
  const handle = OpenProcess(0x1000 /* query, limited */, false, pidOf(hwnd))
  if (!handle) return ''
  try {
    const name = new Uint16Array(1024)
    const size = [name.length]
    return QueryFullProcessImageNameW(handle, 0, name, size) ? path.win32.basename(utf16(name, size[0])).toLowerCase() : ''
  } finally {
    CloseHandle(handle)
  }
}

function titleOf(hwnd) {
  const text = new Uint16Array(256)
  return utf16(text, GetWindowTextW(hwnd, text, text.length))
}

function sizeOf(hwnd) {
  const r = {}
  GetWindowRect(hwnd, r)
  return { width: r.right - r.left, height: r.bottom - r.top, x: r.left, y: r.top }
}

/** The first visible window that `match(program, title)` accepts. */
function findWindow(match) {
  let found = 0
  EnumWindows((hwnd) => {
    if (!IsWindowVisible(hwnd)) return true
    const size = sizeOf(hwnd)
    if (!IsIconic(hwnd) && (size.width < 200 || size.height < 150)) return true
    if (!match(programOf(hwnd), titleOf(hwnd))) return true
    found = hwnd
    return false
  }, 0)
  return found
}

const isOpen = (hwnd) => !!hwnd && IsWindowVisible(hwnd)
const isMinimized = (hwnd) => IsIconic(hwnd)
const minimize = (hwnd) => ShowWindow(hwnd, 6)
const foreground = () => GetForegroundWindow()

function bringForward(hwnd) {
  AllowSetForegroundWindow(pidOf(hwnd))
  if (IsIconic(hwnd)) ShowWindow(hwnd, 9)
  if (SetForegroundWindow(hwnd) && GetForegroundWindow() === hwnd) return true
  // Windows lets only the program with the latest input change what is in front:
  // a key that no keyboard has makes that us.
  press(0xe8)
  return SetForegroundWindow(hwnd)
}

/** Does this window cover the whole main screen? */
function isFullScreen(hwnd) {
  const { width, height } = sizeOf(hwnd)
  return width >= GetSystemMetrics(0) && height >= GetSystemMetrics(1)
}

function press(vk) {
  const key = (flags) => ({ type: 1, ki: { wVk: vk, wScan: 0, dwFlags: flags, time: 0, dwExtraInfo: 0, pad: new Array(8).fill(0) } })
  return SendInput(2, [key(0), key(2)], koffi.sizeof(INPUT))
}

/** Types text into whatever has the keyboard, in any language. */
function type(text) {
  const keys = [...Buffer.from(text, 'utf16le').entries()].filter(([i]) => i % 2 === 0).map(([i]) => Buffer.from(text, 'utf16le').readUInt16LE(i))
  const inputs = keys.flatMap((unit) => [4, 6].map((flags) => ({ type: 1, ki: { wVk: 0, wScan: unit, dwFlags: flags, time: 0, dwExtraInfo: 0, pad: new Array(8).fill(0) } })))
  return inputs.length ? SendInput(inputs.length, inputs, koffi.sizeof(INPUT)) : 0
}

const CURSORINFO = koffi.struct('CURSORINFO', { cbSize: 'uint32', flags: 'uint32', hCursor: 'intptr_t', x: 'long', y: 'long' })
const GetCursorInfo = user32.func('bool __stdcall GetCursorInfo(_Inout_ CURSORINFO *info)')
/** Games hide the pointer while it aims. */
function pointerShown() {
  const info = { cbSize: koffi.sizeof(CURSORINFO), flags: 0, hCursor: 0, x: 0, y: 0 }
  return GetCursorInfo(info) && (info.flags & 1) === 1
}

/** Milliseconds since the mouse, the touchscreen or the keyboard was last used. */
function idleFor() {
  const info = { cbSize: 8, dwTime: 0 }
  GetLastInputInfo(info)
  return (GetTickCount() - info.dwTime) >>> 0
}

module.exports = { findWindow, programOf, titleOf, isOpen, isMinimized, minimize, foreground, bringForward, isFullScreen, press, type, pointerShown, idleFor, inputSize: koffi.sizeof(INPUT), F11: 0x7a }
