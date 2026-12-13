// YouTube's TV page counts on a remote control: without one there is no way back. Two buttons at the top
// right, for a finger or a mouse: Back (what the remote's key does) and Home (YouTube's first page).
const FOR = 4500          // ms they stay over a playing video after the last touch
const AGAIN = 350         // ms in which a second press is the same press
const BACK = 32769        // the code a gamepad's B sends, which the page understands

const STYLE = `
#sm-buttons { position: fixed; z-index: 998; top: 4.6vh; right: 5vw; display: flex; gap: .6vh; padding: .7vh; border-radius: 99vh;
  background: rgba(34,36,42,.62); box-shadow: inset 0 0 0 1px rgba(255,255,255,.16), 0 .6vh 2.4vh rgba(0,0,0,.35);
  backdrop-filter: blur(18px) saturate(1.4); opacity: 0; visibility: hidden; transition: opacity .18s, visibility 0s .18s }
#sm-buttons.on { opacity: 1; visibility: visible; transition: opacity .18s }
#sm-buttons div { width: 11.5vh; height: 10vh; border-radius: 99vh; display: grid; place-items: center; cursor: pointer; transition: background .12s }
#sm-buttons div.down { background: rgba(255,255,255,.28) }
#sm-buttons svg { width: 5vh; height: 5vh; fill: none; stroke: #fff; stroke-width: 2; stroke-linecap: round; stroke-linejoin: round; pointer-events: none }`

const ICONS = {
  back: 'M19.5 12H5M11 5.5 4.5 12l6.5 6.5',
  home: 'M4 11.2 12 4.5l8 6.7V19a1.5 1.5 0 0 1-1.5 1.5H15v-5.2a1 1 0 0 0-1-1h-4a1 1 0 0 0-1 1v5.2H5.5A1.5 1.5 0 0 1 4 19Z',
}

const page = () => document.body.className.match(/WEB_PAGE_TYPE_(\w+)/)?.[1]
const atHome = () => /^(#\/?(\?.*)?)?$/.test(location.hash) && page() === 'BROWSE'

const key = (type) => document.dispatchEvent(Object.assign(new Event(type), { keyCode: BACK }))
const actions = {
  back() {
    key('keydown')
    setTimeout(key, 50, 'keyup')
  },
  home() {
    require('../vendor/vacuumtube/src/preload/util/resolveCommandModifiers.js').resolveCommand({ browseEndpoint: { browseId: 'default' } })
  },
}

function start() {
  let used = 0            // when a pointer was last seen
  let pointer = true      // false once a keyboard or a gamepad is used: those have their own Back
  let pressed = null
  let acted = 0
  let box = null

  const show = () => box?.classList.toggle('on', pointer && !!page() && !atHome() && (page() !== 'WATCH' || !!pressed || Date.now() - used < FOR || !!document.querySelector('video')?.paused))
  const press = (button) => {
    pressed?.classList.remove('down')
    pressed = button
    pressed?.classList.add('down')
  }

  // On the window and before anything else: the page presses whatever has its focus on any pointer it hears of.
  for (const type of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel', 'mousedown', 'mousemove', 'mouseup', 'touchstart', 'touchmove', 'touchend', 'click'])
    window.addEventListener(type, (event) => {
      const button = box?.contains(event.target) ? event.target.closest('[data-do]') : null
      if (type.startsWith('pointer')) {
        used = Date.now()
        pointer = true
      }
      if (type === 'pointerdown') press(event.button ? null : button)
      if (type === 'pointerup' && pressed) {
        const { left, right, top, bottom } = pressed.getBoundingClientRect()
        const inside = event.clientX >= left && event.clientX <= right && event.clientY >= top && event.clientY <= bottom
        // Already home, a second Back would leave YouTube.
        if (inside && !atHome() && Date.now() - acted > AGAIN) {
          acted = Date.now()
          actions[pressed.dataset.do]()
        }
        press(null)
      }
      if (type === 'pointercancel') press(null)
      if (box?.contains(event.target)) event.stopImmediatePropagation()
      show()
    }, true)

  const other = () => {
    pointer = false
    show()
  }
  window.addEventListener('keydown', (event) => event.isTrusted && other(), true)
  require('../vendor/vacuumtube/src/preload/util/controller.js').on('down', other)

  window.addEventListener('load', () => {
    const style = document.createElement('style')
    style.textContent = STYLE
    document.head.append(style)
    box = document.createElement('div')
    box.id = 'sm-buttons'
    for (const [name, label] of [['back', 'Back'], ['home', 'YouTube home']]) {
      const button = document.createElement('div')
      button.dataset.do = name
      button.setAttribute('role', 'button')
      button.setAttribute('aria-label', label)
      const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg')
      svg.setAttribute('viewBox', '0 0 24 24')
      const path = document.createElementNS('http://www.w3.org/2000/svg', 'path')
      path.setAttribute('d', ICONS[name])
      svg.append(path)
      button.append(svg)
      box.append(button)
    }
    document.body.append(box)
    setInterval(show, 250)
  })
}

if (location.host === 'www.youtube.com' && location.pathname === '/tv' && window === window.top) start()
