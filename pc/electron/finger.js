// Moonlight sends a finger as a mouse: down, move, up, and the network bunches the moves up. This makes
// a finger of it again: a tap stays a click, and anything that moves becomes a touch that glides evenly
// under the page, so the app scrolls and coasts as it would on a tablet.
// No Windows calls here, so that it can be tested. `out` receives what to do instead.
const SLOP = 0.014        // of the screen's height: less is a shaky tap
const HELD = 600          // ms: a longer press that went nowhere is not a tap
const EVERY = [14, 80]    // ms between moves, as they arrive: the touch takes that long to reach each one, so it never waits
const LEAVE = 45          // ms the touch goes on at the finger's speed before it lifts: that is what makes a page coast
const STILL = 70          // ms it rests before it lifts when the finger had stopped: no coasting
const COASTING = 3000     // ms after a flick in which the next touch must stop the page at once

class Finger {
  constructor(out) {
    this.out = out
    this.state = 'up'       // up, undecided, touch, leaving
    this.moved = this.flicked = -1e9
    this.setup({})
  }
  setup({ width = 1920, height = 1080 }) {
    Object.assign(this, { width, height })
  }
  get busy() { return this.state === 'touch' || this.state === 'leaving' }

  // down, move and up answer: must Windows forget this event?
  down(x, y, t) {
    if (this.state === 'leaving') this.lift(t)
    // The touchscreen mode puts the pointer under the finger just before it presses. The trackpad mode
    // does not, and counts from where the pointer is: there the pointer has to keep moving.
    this.placed = t - this.moved < 150
    this.from = this.target = { x, y }
    this.trail = [{ x, y, t }]
    this.every = 20
    this.state = 'undecided'
    if (t - this.flicked < COASTING) this.touch(t)
    return true
  }
  move(x, y, t) {
    this.moved = t
    if (this.state === 'undecided' && Math.hypot(x - this.from.x, y - this.from.y) >= this.height * SLOP) this.touch(t)
    if (this.state !== 'touch') return false
    const gap = t - this.trail.at(-1).t
    if (gap > 4) {
      this.every = Math.min(EVERY[1], Math.max(EVERY[0], gap > this.every ? gap : this.every * 0.8 + gap * 0.2))
      this.due = t + this.every * 1.1
    }
    this.target = { x, y }
    this.trail = this.trail.filter((p) => t - p.t < 240).concat({ x, y, t })
    return this.placed
  }
  up(t) {
    if (this.state === 'undecided') {
      this.state = 'up'
      if (t - this.trail[0].t < HELD) this.out.click()
    } else if (this.state === 'touch') {
      this.speed = this.speedAt(t)
      this.state = 'leaving'
      this.left = t
      if (this.speed.x || this.speed.y) this.flicked = t
    } else return false
    return true
  }

  touch(t) {
    this.state = 'touch'
    this.at = { ...this.from }
    this.ticked = t
    this.due = t + this.every
    this.out.touch('down', this.at)
  }
  lift() {
    this.state = 'up'
    this.out.touch('up', this.at)
  }
  /** Pixels per ms, over at least 45 ms: less would measure the network. */
  speedAt(t) {
    if (t - this.trail.at(-1).t > 90) return { x: 0, y: 0 }
    // Moves that come in bunches: the last bunch was cut short by the finger leaving, so it counts for nothing.
    const whole = this.every > 30 ? this.trail.filter((p) => this.trail.at(-1).t - p.t > 4) : this.trail
    const trail = whole.length > 1 && whole.at(-1).t - whole[0].t >= 30 ? whole : this.trail
    const last = trail.at(-1), first = trail.findLast((p) => last.t - p.t >= 45) ?? trail[0]
    const ms = Math.max(last.t - first.t, 16)
    const v = { x: (last.x - first.x) / ms, y: (last.y - first.y) / ms }
    const size = Math.hypot(v.x, v.y), most = this.height / 200
    if (size < this.height / 8000) return { x: 0, y: 0 }
    return size > most ? { x: (v.x * most) / size, y: (v.y * most) / size } : v
  }
  /** Every few milliseconds while `busy`. */
  tick(t) {
    if (!this.busy) return
    const ms = Math.min(40, t - this.ticked)
    if (ms <= 0) return
    this.ticked = t
    const { at, target, speed } = this
    const go = (x, y) => (this.at = { x: Math.min(this.width - 1, Math.max(0, x)), y: Math.min(this.height - 1, Math.max(0, y)) })
    if (this.state === 'leaving' && (speed.x || speed.y)) {
      go(at.x + speed.x * ms, at.y + speed.y * ms)
      this.out.touch('move', this.at)
      const short = (target.x - this.at.x) * speed.x + (target.y - this.at.y) * speed.y > 0 // not yet where the finger was
      if (t - this.left >= (short ? LEAVE * 2.5 : LEAVE)) this.lift()
      return
    }
    const part = this.due - t > 0 ? ms / (this.due - t + ms) : 1
    go(at.x + (target.x - at.x) * part, at.y + (target.y - at.y) * part)
    this.out.touch('move', this.at)
    if (this.state === 'leaving' && t - this.left >= STILL) this.lift()
  }
}
module.exports = { Finger }
