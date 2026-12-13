// Point at the grip, or tap it: the house comes out. Tap the house: home. It can also be pulled out to
// the left and let go, as far as it fills. With Stremio, or your own app, a keyboard waits under the house.
const { salon } = window
const grip = document.getElementById('handle')
const page = document.documentElement
let from = null // where the finger went down, and whether the house was already out
let pulled = 0
let openedAt = 0

const reach = () => screen.height * 0.12
function show(p) {
  pulled = p
  page.style.setProperty('--p', p.toFixed(3))
  page.classList.toggle('ready', p >= 1)
}
function letGo() {
  if (!from) return
  const { out } = from
  from = null
  page.classList.remove('held')
  // Pulled all the way, or a tap on the house that was already out.
  if (pulled >= 1 || (out && pulled < 0.15)) salon.home()
  else salon.handleRest(4000)
  show(0)
}
grip.addEventListener('pointerdown', (event) => {
  if (event.button !== 0 || from) return
  try { grip.setPointerCapture(event.pointerId) } catch {}
  from = { x: event.screenX, out: openedAt && performance.now() - openedAt > 250 } // the tap that brought it out is not yet a tap on it
  page.classList.add('held')
  show(0)
  salon.handle()
})
grip.addEventListener('pointermove', (event) => {
  if (from) show(Math.min(1, Math.max(0, (from.x - event.screenX) / reach())))
})
grip.addEventListener('pointerup', letGo)
grip.addEventListener('pointercancel', letGo)
grip.addEventListener('lostpointercapture', letGo)
page.addEventListener('pointerenter', () => salon.handle())
page.addEventListener('pointerleave', () => from || salon.handleRest(700))
const keys = document.getElementById('keys')
keys.addEventListener('pointerdown', (event) => event.stopPropagation())
keys.addEventListener('click', () => openedAt && performance.now() - openedAt > 250 && salon.keys(true))
salon.on('expanded', (what) => {
  openedAt = what ? openedAt || performance.now() : 0
  page.classList.toggle('open', !!what)
  page.classList.toggle('typing', what === 'keys')
})

// Hold View (Share) or the logo button for a second, with any gamepad, whatever has the focus.
let since = 0
let done = false
setInterval(() => {
  const held = navigator.getGamepads().some((pad) => pad && (pad.buttons[8]?.pressed || pad.buttons[16]?.pressed))
  if (!held) {
    since = 0
    done = false
  } else if (!since) since = performance.now()
  else if (!done && performance.now() - since > 900) {
    done = true
    salon.padHome()
  }
}, 50)
