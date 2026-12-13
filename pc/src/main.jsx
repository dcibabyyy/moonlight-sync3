import { useEffect, useRef, useState } from 'react'
import { createRoot } from 'react-dom/client'

import { GlassCard } from './components/liquid-glass/glass-card'
import { GlassLayer, GlassStyles } from './components/liquid-glass/glass-layer'
import { GlassLens } from './components/liquid-glass/glass-lens'
import { useWords } from './input'
import { Own, Steam, Stremio, YouTube } from './marks'
import './styles.css'

const { salon } = window
const first = await salon.state()

const APPS = [
  first.own ? { id: 'own', name: first.own.name, Mark: () => <Own {...first.own} /> } : { id: 'stremio', name: 'Stremio', Mark: Stremio },
  { id: 'steam', name: 'Steam', Mark: Steam },
  { id: 'youtube', name: 'YouTube', Mark: YouTube },
]
const VIEWS = ['dawn', 'day', 'dusk', 'night']
const VIEW_NAMES = { auto: 'Auto', dawn: 'Dawn', day: 'Day', dusk: 'Dusk', night: 'Night' }
const viewAt = (hour) => (hour >= 5 && hour < 9 ? 'dawn' : hour >= 9 && hour < 17 ? 'day' : hour >= 17 && hour < 21 ? 'dusk' : 'night')

// Clear glass with a light frost: the horizon has to bend through it, the names have to stay readable.
const shelfOptics = (tint) => ({ saturation: 1.35, refraction: 1.15, bendDepth: 0.8, bendCurve: 7, dark: { tintColor: '#0c121c', tint, borderAlpha: 0.34 } })
// The day view is nearly white behind the shelf: more tint there, or white names would not read.
const SHELF = { dawn: shelfOptics(0.36), day: shelfOptics(0.58), dusk: shelfOptics(0.36), night: shelfOptics(0.3) }

function useNow() {
  const [now, setNow] = useState(() => new Date())
  useEffect(() => {
    let timer
    const tick = () => {
      setNow(new Date())
      timer = setTimeout(tick, 60000 - (Date.now() % 60000) + 20)
    }
    timer = setTimeout(tick, 60000 - (Date.now() % 60000) + 20)
    return () => clearTimeout(timer)
  }, [])
  return now
}

function Clock({ now, clock24 }) {
  const time = now.toLocaleTimeString('en-CA', { hour: 'numeric', minute: '2-digit', hour12: !clock24 }).replace(/\s?[ap]\.?m\.?/i, '')
  return (
    <div className="clock">
      <div className="time">{time}</div>
      <div className="date">{now.toLocaleDateString('en-CA', { weekday: 'long', day: 'numeric', month: 'long' })}</div>
    </div>
  )
}

function Settings({ settings, change, close, word }) {
  const [at, setAt] = useState({ row: 0, view: Math.max(0, ['auto', ...VIEWS].indexOf(settings.backdrop)) })
  const views = ['auto', ...VIEWS]
  const rows = [
    null,
    { name: '24-hour clock', on: settings.clock24, run: () => change({ clock24: !settings.clock24 }) },
    { name: 'Skip sponsors on YouTube', on: settings.sponsors, run: () => change({ sponsors: !settings.sponsors }) },
    { name: 'Open with Windows', on: settings.startup, run: () => change({ startup: !settings.startup }) },
    { name: 'Close syncmedia', run: () => salon.quit() },
  ]
  word.current = (said) => {
    if (said === 'back' || said === 'menu') return close()
    if (said === 'up') return setAt({ ...at, row: Math.max(0, at.row - 1) })
    if (said === 'down') return setAt({ ...at, row: Math.min(rows.length - 1, at.row + 1) })
    if (at.row === 0) {
      if (said === 'ok') return change({ backdrop: views[at.view] })
      return setAt({ ...at, view: Math.min(views.length - 1, Math.max(0, at.view + (said === 'right' ? 1 : -1))) })
    }
    if (said === 'ok') rows[at.row].run()
  }
  return (
    <div className="panel" role="dialog" aria-label="Settings">
      <div className="views">
        {views.map((view, i) => (
          <button key={view} className="view" data-used={settings.backdrop === view || undefined} data-on={(at.row === 0 && at.view === i) || undefined}
            onClick={() => { setAt({ row: 0, view: i }); change({ backdrop: view }) }}>
            {view === 'auto' ? <span className="auto">{VIEWS.map((v) => <img key={v} src={`./backdrops/${v}.jpg`} alt="" />)}</span> : <img src={`./backdrops/${view}.jpg`} alt="" />}
            {VIEW_NAMES[view]}
          </button>
        ))}
      </div>
      {rows.map((row, i) => row && (
        <button key={row.name} className="line" data-on={at.row === i || undefined} role={row.on === undefined ? undefined : 'switch'} aria-checked={row.on}
          onPointerEnter={() => setAt({ ...at, row: i })} onClick={row.run}>
          {row.name}
          {row.on !== undefined && <span className="switch" data-yes={row.on || undefined} />}
        </button>
      ))}
    </div>
  )
}

function Home({ first }) {
  const now = useNow()
  const [settings, setSettings] = useState(first.settings)
  const [installed] = useState(first.installed)
  const [chosen, setChosen] = useState(() => (APPS.find((a) => a.id === localStorage.getItem('last')) ?? APPS[0]).id)
  const [corner, setCorner] = useState(false)
  const [panel, setPanel] = useState(false)
  const [opening, setOpening] = useState('')
  const [word, setWord] = useState('')
  const inPanel = useRef(() => {})
  const pressedAt = useRef(null)
  const pointer = useRef('')

  const change = (what) => {
    setSettings((s) => ({ ...s, ...what }))
    salon.set(what).then((s) => setSettings(s.settings))
  }
  const say = (text) => {
    setWord(text)
    clearTimeout(say.timer)
    say.timer = setTimeout(() => setWord(''), 5000)
  }
  const go = (id) => {
    if (opening) return
    setChosen(id)
    setCorner(false)
    const { name } = APPS.find((a) => a.id === id)
    if (!installed[id]) return say(`${name} is not installed on this PC`)
    localStorage.setItem('last', id)
    setOpening(id)
    setWord('')
    // The highlight arrives first, then the app.
    setTimeout(() => salon.go(id), 260)
  }

  // Sliding the bubble onto an app only chooses it: the lens lets go with a click of its own making.
  // Opening takes a real tap, and one that stayed where it began.
  const tap = (event, id) => {
    if (opening) return
    if (event.nativeEvent.isTrusted && !pressedAt.current?.far) return go(id)
    setCorner(false)
    setChosen(id)
  }

  useEffect(() => {
    const offs = [
      salon.on('home', () => setOpening('')),
      salon.on('failed', (id) => say(`${APPS.find((a) => a.id === id).name} did not open. Try again.`)),
    ]
    return () => offs.forEach((off) => off())
  }, [])

  // A mouse that lies still while the page comes up under it chooses nothing.
  useEffect(() => {
    const note = (event) => (pointer.current = `${event.clientX} ${event.clientY}`)
    window.addEventListener('pointermove', note)
    return () => window.removeEventListener('pointermove', note)
  }, [])

  useWords((said) => {
    if (panel) return inPanel.current(said)
    if (opening) return said === 'back' && salon.home()
    const i = APPS.findIndex((a) => a.id === chosen)
    if (said === 'menu') setPanel(true)
    else if (said === 'up') setCorner(true)
    else if (said === 'down' || said === 'back') setCorner(false)
    else if (said === 'ok') corner ? setPanel(true) : go(chosen)
    else if (!corner) setChosen(APPS[Math.min(2, Math.max(0, i + (said === 'right' ? 1 : -1)))].id)
  })

  const view = settings.backdrop === 'auto' ? viewAt(now.getHours()) : settings.backdrop
  const previous = useRef(view)
  const [under, setUnder] = useState(null)
  // While one view fades into the next, the glass pictures it every frame; then it rests.
  const [moving, setMoving] = useState(true)
  useEffect(() => {
    if (previous.current !== view) setUnder(previous.current)
    previous.current = view
    setMoving(true)
    const timer = setTimeout(() => {
      setUnder(null)
      setMoving(false)
    }, 1700)
    return () => clearTimeout(timer)
  }, [view])

  return (
    <div className={`stage ${opening ? 'opening' : ''}`}>
      <GlassStyles />
      {under && <img key={`u-${under}`} className="backdrop" src={`./backdrops/${under}.jpg`} alt="" style={{ zIndex: -3 }} />}
      <img key={view} className="backdrop arriving" src={`./backdrops/${view}.jpg`} alt="" />
      <Clock now={now} clock24={settings.clock24} />
      <div className="corner">
        <button className="round" data-glass-host="" data-on={(corner && !panel) || undefined} aria-label="Settings" onClick={() => setPanel(true)}>
          <GlassLayer material="clear" tint={0.16} live={moving} />
          <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 8h9m5 0h2M4 16h2m5 0h9" /><circle cx="15.5" cy="8" r="2.5" /><circle cx="8.5" cy="16" r="2.5" /></svg>
        </button>
      </div>
      <div className="shelf-place">
        <GlassCard className="shelf rounded-[calc(var(--u)*7.5)]" blur={5} live={moving} optics={SHELF[view]}>
          <div className="row" role="radiogroup" aria-label="Apps" data-glass-host="" onPointerDown={(event) => (pressedAt.current = { x: event.clientX, y: event.clientY, far: false })}
            onPointerMove={(event) => { const from = pressedAt.current; if (from && event.buttons && Math.hypot(event.clientX - from.x, event.clientY - from.y) > innerHeight * 0.022) from.far = true }}>
            <GlassLens value={chosen} live={moving || !!opening} />
            {APPS.map(({ id, name, Mark }) => (
              <button key={id} className="tile" role="radio" aria-checked={chosen === id} tabIndex={-1} data-chosen={opening === id || undefined}
                onPointerEnter={(event) => event.pointerType === 'mouse' && !event.buttons && !opening && !panel && pointer.current && pointer.current !== `${event.clientX} ${event.clientY}` && setChosen(id)} 
                onClick={(event) => tap(event, id)}>
                {chosen === id && <span aria-hidden className="spot" data-glass-highlight="" data-hidden={corner || undefined} />}
                <span className="mark"><Mark /></span>
                <span className="name">{opening === id ? 'Opening' : name}</span>
              </button>
            ))}
          </div>
        </GlassCard>
      </div>
      {word && <div className="word" role="status">{word}</div>}
      <div className="veil" data-on={panel || undefined} onClick={() => setPanel(false)} />
      {panel && <Settings settings={settings} change={change} close={() => setPanel(false)} word={inPanel} />}
    </div>
  )
}

createRoot(document.getElementById('root')).render(<Home first={first} />)
