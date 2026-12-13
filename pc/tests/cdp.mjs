// Drives a Salon that runs beyond the screen's edge, through Chromium's own debugging port.
import { spawn } from 'node:child_process'
import { mkdtempSync, writeFileSync, mkdirSync } from 'node:fs'
import { tmpdir } from 'node:os'
import path from 'node:path'
import { createServer } from 'node:net'
import { createRequire } from 'node:module'

const root = path.join(import.meta.dirname, '..')
export const sleep = (ms) => new Promise((done) => setTimeout(done, ms))
export const SHOTS = process.env.SHOTS ?? path.join(tmpdir(), 'salon-shots')

const freePort = () => new Promise((done) => { const s = createServer().listen(0, '127.0.0.1', () => { const { port } = s.address(); s.close(() => done(port)) }) })

export async function start(size, { data = mkdtempSync(path.join(tmpdir(), 'salon-')), port, env = {}, exe = process.env.SALON_EXE, args = [root] } = {}) {
  port ??= await freePort()
  const electron = exe ?? createRequire(import.meta.url)('electron')
  const child = spawn(electron, [...(exe ? [] : args), `--remote-debugging-port=${port}`, '--force-device-scale-factor=1', '--mute-audio'], { env: { ...process.env, ...(size ? { SALON_SIZE: size } : {}), SALON_DATA: data, ...env }, stdio: ['ignore', 'pipe', 'pipe'] })
  let log = ''
  for (const s of [child.stdout, child.stderr]) s.on('data', (d) => (log += d))
  let stopping = false
  child.on('exit', (code, signal) => { if (!stopping) { console.log(`SALON ENDED BY ITSELF: code ${code}, signal ${signal}\n` + log.split('\n').slice(-12).join('\n')); process.exit(1) } })
  const targets = async () => (await fetch(`http://127.0.0.1:${port}/json`)).json()
  const attach = async (match, seconds = 15) => {
    for (let i = 0; i < seconds * 5; i++) {
      try {
        const target = (await targets()).find((t) => t.webSocketDebuggerUrl && match(t.url))
        if (target) return await connect(target)
      } catch {}
      await sleep(200)
    }
    throw new Error(`no page; log:\n${log}`)
  }
  return { child, data, attach, targets, log: () => log, stop: () => new Promise((done) => { stopping = true; child.once('exit', done); child.kill() }) }
}

async function connect(target) {
  const socket = new WebSocket(target.webSocketDebuggerUrl)
  await new Promise((done, fail) => { socket.onopen = done; socket.onerror = fail })
  let id = 0
  const waiting = new Map()
  const console = []
  socket.onmessage = ({ data }) => {
    const m = JSON.parse(data)
    if (m.id) { waiting.get(m.id)?.(m); waiting.delete(m.id) }
    else if (m.method === 'Page.screencastFrame') api.onFrame?.(m.params)
    else if (m.method === 'Runtime.exceptionThrown') console.push('exception: ' + (m.params.exceptionDetails.exception?.description ?? m.params.exceptionDetails.text))
    else if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') console.push('error: ' + m.params.args.map((a) => a.value ?? a.description).join(' '))
    else if (m.method === 'Log.entryAdded' && m.params.entry.level === 'error') console.push('log: ' + m.params.entry.text + ' ' + (m.params.entry.url ?? ''))
  }
  socket.onclose = () => { for (const done of waiting.values()) done({}) ; waiting.clear() }
  const send = (method, params = {}) => new Promise((done) => { waiting.set(++id, done); socket.send(JSON.stringify({ id, method, params })) })
  await send('Runtime.enable')
  await send('Log.enable')
  const api = {
    console, send, url: target.url,
    run: async (expression) => {
      const r = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true, userGesture: true })
      if (r.result?.exceptionDetails) throw new Error(r.result.exceptionDetails.exception?.description)
      return r.result?.result?.value
    },
    key: async (key, code = key, vk = { ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40, Enter: 13, Escape: 27 }[key]) => {
      await send('Input.dispatchKeyEvent', { type: 'rawKeyDown', key, code, windowsVirtualKeyCode: vk })
      await send('Input.dispatchKeyEvent', { type: 'keyUp', key, code, windowsVirtualKeyCode: vk })
    },
    click: async (x, y) => {
      for (const type of ['mouseMoved', 'mousePressed', 'mouseReleased']) await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 })
    },
    mouse: (type, x, y, buttons = 1) => send('Input.dispatchMouseEvent', { type: { down: 'mousePressed', up: 'mouseReleased', move: 'mouseMoved' }[type], x, y, button: buttons || type !== 'move' ? 'left' : 'none', buttons: type === 'up' ? 0 : buttons, clickCount: type === 'move' ? 0 : 1 }),
    shot: async (name) => {
      const r = await Promise.race([send('Page.captureScreenshot', { format: 'png' }), sleep(4000).then(() => ({}))])
      if (!r.result?.data) return // A window that was never shown has no picture.
      mkdirSync(SHOTS, { recursive: true })
      writeFileSync(path.join(SHOTS, name + '.png'), Buffer.from(r.result.data, 'base64'))
    },
  }
  return api
}
