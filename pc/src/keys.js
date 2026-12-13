// The keyboard for Stremio. It never takes the focus: what it types goes where the cursor blinks.
const { salon } = window
const icon = (d) => `<svg viewBox="0 0 24 24" aria-hidden="true"><path d="${d}" /></svg>`
const BACK = icon('M9 5.5h10.5A1.5 1.5 0 0 1 21 7v10a1.5 1.5 0 0 1-1.5 1.5H9L3 12Zm3.5 4 5 5m0-5-5 5')
const HIDE = icon('m6 9.5 6 6 6-6')
const ROWS = [
  [...'1234567890'],
  [...'qwertyuiop'],
  [...'asdfghjkl', "'"],
  [...'zxcvbnm', '-', { key: 'back', html: BACK, name: 'Delete', wide: 2, again: true }],
  [{ hide: true, html: HIDE, name: 'Hide the keyboard', wide: 2 }, { text: ' ', html: 'space', name: 'Space', wide: 5.5 }, { key: 'enter', html: 'Search', name: 'Search', wide: 2.5, strong: true }],
]

const board = document.getElementById('keys')
for (const row of ROWS) {
  const line = document.createElement('div')
  for (const entry of row) {
    const what = typeof entry === 'string' ? { text: entry, html: entry } : entry
    const key = document.createElement('button')
    key.innerHTML = what.html
    key.setAttribute('aria-label', what.name ?? what.text)
    key.style.flexGrow = what.wide ?? 1
    if (what.strong) key.className = 'strong'
    if (what.name) key.dataset.word = ''
    let timer = 0
    const say = () => (what.hide ? salon.keys(false) : salon.type(what.key ? { key: what.key } : { text: what.text }))
    const stop = () => {
      clearTimeout(timer)
      key.removeAttribute('data-down')
    }
    key.addEventListener('pointerdown', (event) => {
      if (event.button !== 0) return
      key.dataset.down = ''
      if (what.hide) return
      say()
      // Delete, held, goes on.
      if (what.again) timer = setTimeout(function more() { say(); timer = setTimeout(more, 70) }, 450)
    })
    key.addEventListener('pointerup', () => what.hide && 'down' in key.dataset && say())
    for (const end of ['pointerup', 'pointerleave', 'pointercancel']) key.addEventListener(end, stop)
    line.append(key)
  }
  board.append(line)
}
