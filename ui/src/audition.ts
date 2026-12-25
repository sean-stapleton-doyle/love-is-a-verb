// The test player panel, shown only in the Standalone app (docs/audition.md).
// It talks to the plugin through the audition native functions and listens to
// the "audition" event; see Source/editor/AuditionBindings.h.

import { getNativeFunction } from './juce/index.js'

export interface SourceChoice {
  id: string
  name: string
}

/** The "audition" event's payload, and part of auditionSources' answer. */
export interface AuditionStatus {
  sources: SourceChoice[]
  selected: string
  source: string
  playing: boolean
  position: number
  length: number
  loading: boolean
  rendering: boolean
  progress: number
  lastRender: string
  error: string
  note: string
}

interface Answer {
  ok: boolean
  error?: string
}

type Sources = Answer & AuditionStatus & { repeat: boolean; gap: number; level: number; tempo: number }

async function call<Result = Answer>(name: string, ...params: unknown[]): Promise<Result> {
  return (await getNativeFunction(name)(...params)) as Result
}

export const formatGap = (seconds: number): string => `${seconds.toFixed(1)} s`
export const formatLevel = (db: number): string => `${db > 0 ? '+' : ''}${db.toFixed(1)} dB`

/** The status line: what the panel is doing, or the last thing it did. */
export function statusText(s: AuditionStatus): string {
  if (s.error) return s.error
  if (s.loading) return 'Loading…'
  if (s.rendering) return `Rendering ${String(Math.round(s.progress * 100))} %`
  const note = s.note ? ` (${s.note})` : ''
  if (s.playing) return `${s.position.toFixed(1)} / ${s.length.toFixed(1)} s${note}`
  if (s.lastRender) return `Saved ${s.lastRender}`
  return note.trim()
}

function option(choice: SourceChoice): HTMLOptionElement {
  const o = document.createElement('option')
  o.value = choice.id
  o.textContent = choice.name
  return o
}

function within(root: HTMLElement, selector: string): HTMLElement {
  const found = root.querySelector<HTMLElement>(selector)
  if (!found) throw new Error(`The audition panel has no ${selector}`)
  return found
}

/**
 * Shows and binds the panel under root, if this is the Standalone app.
 * Returns whether it did.
 */
export async function bindAudition(root: HTMLElement): Promise<boolean> {
  const info = await call<{ standalone?: boolean }>('getHostInfo')
  if (!info.standalone) return false

  const source = within(root, '#audition-source') as HTMLSelectElement
  const open = within(root, '#audition-open') as HTMLButtonElement
  const play = within(root, '#audition-play') as HTMLButtonElement
  const repeat = within(root, '#audition-repeat') as HTMLInputElement
  const gap = within(root, '#audition-gap') as HTMLInputElement
  const gapValue = within(root, '#audition-gap-value') as HTMLOutputElement
  const level = within(root, '#audition-level') as HTMLInputElement
  const levelValue = within(root, '#audition-level-value') as HTMLOutputElement
  const tempo = within(root, '#audition-tempo') as HTMLInputElement
  const render = within(root, '#audition-render') as HTMLButtonElement
  const reveal = within(root, '#audition-reveal') as HTMLButtonElement
  const status = within(root, '#audition-status')

  let playing = false
  let localError = ''

  const show = (s: AuditionStatus): void => {
    const listed = [...source.options].map((o) => `${o.value}=${o.text}`).join('|')
    if (listed !== s.sources.map((c) => `${c.id}=${c.name}`).join('|')) {
      source.replaceChildren(...s.sources.map(option))
    }
    source.value = s.selected

    playing = s.playing
    play.textContent = playing ? 'Stop' : 'Play'
    play.setAttribute('aria-pressed', String(playing))

    render.disabled = s.rendering
    reveal.hidden = !s.lastRender || s.rendering

    const error = s.error || localError
    status.textContent = statusText({ ...s, error })
    status.classList.toggle('error', error !== '')
  }

  // A refusal from a call shows until the next status from the plugin.
  const report = (answer: Answer): void => {
    localError = answer.ok ? '' : (answer.error ?? 'That didn’t work')
    if (localError) {
      status.textContent = localError
      status.classList.add('error')
    }
  }

  const initial = await call<Sources>('auditionSources')
  repeat.checked = initial.repeat
  gap.value = String(initial.gap)
  gapValue.textContent = formatGap(initial.gap)
  level.value = String(initial.level)
  levelValue.textContent = formatLevel(initial.level)
  tempo.value = String(initial.tempo)
  show(initial)

  window.__JUCE__.backend.addEventListener('audition', (payload) => {
    localError = ''
    show(payload as AuditionStatus)
  })

  source.addEventListener('change', () => { void call('auditionSelect', source.value).then(report) })
  open.addEventListener('click', () => { void call('auditionOpenFile').then(report) })
  play.addEventListener('click', () => { void call(playing ? 'auditionStop' : 'auditionPlay').then(report) })
  repeat.addEventListener('change', () => { void call('auditionSet', { repeat: repeat.checked }).then(report) })

  gap.addEventListener('input', () => {
    const seconds = Number(gap.value)
    gapValue.textContent = formatGap(seconds)
    void call('auditionSet', { gap: seconds }).then(report)
  })

  level.addEventListener('input', () => {
    const db = Number(level.value)
    levelValue.textContent = formatLevel(db)
    void call('auditionSet', { level: db }).then(report)
  })

  // On change, not on input: typing 120 passes through 1 and 12.
  tempo.addEventListener('change', () => {
    const typed = tempo.valueAsNumber
    const bpm = Number.isNaN(typed) ? 100 : Math.min(240, Math.max(40, typed))
    tempo.value = String(bpm)
    void call('auditionSet', { tempo: bpm }).then(report)
  })

  render.addEventListener('click', () => { void call('auditionRender').then(report) })
  reveal.addEventListener('click', () => { void call('auditionReveal').then(report) })

  root.hidden = false
  return true
}
