// Arrows, gamepad and stick say the same eight words: left right up down ok back menu.
import { useEffect, useRef } from 'react'

const KEYS = { ArrowLeft: 'left', ArrowRight: 'right', ArrowUp: 'up', ArrowDown: 'down', Enter: 'ok', ' ': 'ok', Escape: 'back', Backspace: 'back', ContextMenu: 'menu' }
const BUTTONS = { 0: 'ok', 1: 'back', 9: 'menu', 12: 'up', 13: 'down', 14: 'left', 15: 'right' }
const REPEAT = { first: 420, next: 130 }

/** Which word each connected pad says now. Several pads (Steam adds a copy of its own) count as one. */
function heldWords() {
  const held = new Set()
  for (const pad of navigator.getGamepads()) {
    if (!pad?.connected) continue
    for (const [button, word] of Object.entries(BUTTONS)) if (pad.buttons[button]?.pressed) held.add(word)
    const [x = 0, y = 0] = pad.axes
    if (Math.abs(x) > 0.55 && Math.abs(x) >= Math.abs(y)) held.add(x < 0 ? 'left' : 'right')
    else if (Math.abs(y) > 0.55) held.add(y < 0 ? 'up' : 'down')
  }
  return held
}

export function useWords(onWord) {
  const listener = useRef(onWord)
  listener.current = onWord
  useEffect(() => {
    const say = (word) => {
      document.body.classList.add('still')
      listener.current(word)
    }
    const onKey = (event) => {
      const word = KEYS[event.key]
      if (!word || event.altKey || event.ctrlKey || event.metaKey) return
      event.preventDefault()
      if (event.repeat && (word === 'ok' || word === 'back' || word === 'menu')) return
      say(word)
    }
    const onMove = () => document.body.classList.remove('still')

    // Whatever is still held when the home screen gets the focus back was meant for another app.
    let ignore = new Set(heldWords())
    const next = new Map()
    let frame = 0
    const poll = (now) => {
      frame = requestAnimationFrame(poll)
      const held = heldWords()
      if (!document.hasFocus()) {
        ignore = held
        next.clear()
        return
      }
      for (const word of ignore) if (!held.has(word)) ignore.delete(word)
      for (const word of next.keys()) if (!held.has(word)) next.delete(word)
      for (const word of held) {
        if (ignore.has(word)) continue
        const due = next.get(word)
        if (due === undefined) next.set(word, now + REPEAT.first)
        else if (now < due || word === 'ok' || word === 'back' || word === 'menu') continue
        else next.set(word, now + REPEAT.next)
        say(word)
      }
    }
    frame = requestAnimationFrame(poll)
    window.addEventListener('keydown', onKey)
    window.addEventListener('pointermove', onMove)
    return () => {
      cancelAnimationFrame(frame)
      window.removeEventListener('keydown', onKey)
      window.removeEventListener('pointermove', onMove)
    }
  }, [])
}
