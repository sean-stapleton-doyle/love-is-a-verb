// Times given as note lengths (docs/buffer-and-sync.md, "Sync"): the menu on a
// time knob's value, how the value then reads, and the time it comes to, for
// the graphs. The plugin works out the same times in Source/dsp/Transport.h
// and PluginProcessor; the editor sends it the tempo with the meter event.

import { getComboBoxState, getSliderState } from './juce/index.js'
import { milliseconds } from './panel'
import { headDelay, tapeHeadChoices, tapeSpeedRange } from './tape'

/** The Sync choices in the parameter's order, and each one's length in quarter notes, or in bars. */
const choices = [
  ['Free', 0], ['1/32', 1 / 8], ['1/16T', 1 / 6], ['1/16', 1 / 4], ['1/16D', 3 / 8], ['1/8T', 1 / 3], ['1/8', 1 / 2],
  ['1/8D', 3 / 4], ['1/4T', 2 / 3], ['1/4', 1], ['1/4D', 3 / 2], ['1/2T', 4 / 3], ['1/2', 2], ['1/2D', 3],
] as const
const bars = [1, 2, 4, 8, 16, 32]

export interface Tempo {
  /** Quarter notes a minute. */
  tempo: number
  /** Quarter notes in a bar. */
  bar: number
}

interface Synced {
  /** The menu's parameter. */
  menu: string
  /** What the menu is called. */
  name: string
  /** The shortest and longest time that fits, in seconds. */
  limits: () => readonly [number, number]
  /** The knob's value, in its own units, that the time comes to. */
  value: (seconds: number) => number
}

let now: Tempo = { tempo: 120, bar: 4 }
const listeners = new Set<() => void>()

/** The delay of the last head that plays, at the fastest speed. */
const lastHeadDelay = () =>
  Math.max(...(tapeHeadChoices[getComboBoxState('tapeHeads').getChoiceIndex()]?.[1] ?? [0]).map((head) => headDelay(head, 1)))

const asMilliseconds = (seconds: number) => seconds * 1000
const same = (seconds: number) => seconds

/** Every knob whose time a note length can set, by its parameter. */
const synced: Partial<Record<string, Synced>> = {
  grainBuffer: { menu: 'grainBufferSync', name: 'Buffer sync', limits: () => [1, 60], value: same },
  grainPosition: { menu: 'grainPositionSync', name: 'Position snap', limits: () => [0, bufferSeconds()], value: asMilliseconds },
  grainDuration: { menu: 'grainDurationSync', name: 'Duration sync', limits: () => [0.005, 2], value: asMilliseconds },
  predelay: { menu: 'predelaySync', name: 'Predelay sync', limits: () => [0, 0.5], value: asMilliseconds },
  expanseDelay: { menu: 'expanseDelaySync', name: 'Delay sync', limits: () => [0.05, 2], value: same },
  ambientBloom: { menu: 'ambientBloomSync', name: 'Bloom sync', limits: () => [0, 4], value: same },
  // The tape speed at which the last head that plays is the note behind.
  repeatRate: {
    menu: 'tapeSync', name: 'Repeat rate sync',
    limits: () => [lastHeadDelay(), lastHeadDelay() * tapeSpeedRange],
    value: (seconds) => 1 - Math.log(seconds / lastHeadDelay()) / Math.log(tapeSpeedRange),
  },
  lfo1Rate: { menu: 'lfo1Sync', name: 'LFO 1 sync', limits: () => [0.5, 100], value: (seconds) => 1 / seconds },
  lfo2Rate: { menu: 'lfo2Sync', name: 'LFO 2 sync', limits: () => [0.5, 100], value: (seconds) => 1 / seconds },
}

/** Whether a note length can set this knob's time. */
export const canSync = (id: string) => synced[id] !== undefined

const syncMenus = Object.values(synced).flatMap((s) => (s ? [s.menu] : []))

/** How many times a length is halved (negative) or doubled to fit, as fitted() in Source/dsp/Transport.h. */
export function timesDoubled(seconds: number, [shortest, longest]: readonly [number, number]): number {
  let length = seconds
  let doubled = 0
  for (; length > longest * (1 + 1e-9); length /= 2) doubled--
  for (; length > 0 && length < shortest * (1 - 1e-9); length *= 2) doubled++
  return doubled
}

/** A choice's length in quarter notes; 0 for Free and the spare places. */
export function noteQuarters(choice: number, bar: number): number {
  return choice < choices.length ? (choices[choice]?.[1] ?? 0) : (bars[choice - choices.length] ?? 0) * bar
}

const count = (n: number) => `${String(n)} ${n === 1 ? 'bar' : 'bars'}`

/** A choice's name, once it has been doubled so many times: "1/8D" doubled is "1/4D", half of "1 bar" is "1/2 bar". */
export function lengthName(choice: number, doubled = 0): string {
  if (choice >= choices.length) {
    const n = (bars[choice - choices.length] ?? 0) * 2 ** doubled
    return n >= 1 ? count(n) : `1/${String(1 / n)} bar`
  }
  const [name] = choices[choice] ?? ['Free']
  const [, under, kind] = /^1\/(\d+)([TD]?)$/.exec(name) ?? []
  if (under === undefined) return name
  const n = Number(under) / 2 ** doubled
  return `${n >= 1 ? `1/${String(n)}` : `${String(1 / n)}/1`}${kind ?? ''}`
}

interface Note {
  choice: number
  doubled: number
  seconds: number
}

/** The note a knob's time comes from just now, made to fit; undefined while it is Free. */
function noteFor(id: string): Note | undefined {
  const sync = synced[id]
  if (!sync) return undefined
  const choice = getComboBoxState(sync.menu).getChoiceIndex()
  const length = (noteQuarters(choice, now.bar) * 60) / now.tempo
  if (length <= 0) return undefined
  const doubled = timesDoubled(length, sync.limits())
  return { choice, doubled, seconds: length * 2 ** doubled }
}

function bufferSeconds(): number {
  return noteFor('grainBuffer')?.seconds ?? getSliderState('grainBuffer').getScaledValue()
}

/** Whether a note length sets this knob's time. Position's only snaps it: the knob still chooses the place. */
export const isSynced = (id: string) => id !== 'grainPosition' && noteFor(id) !== undefined

/** A knob's value in its own units: what its note comes to, or where the knob is. */
export function timeValue(id: string): number {
  const note = noteFor(id)
  return note && isSynced(id) ? (synced[id]?.value(note.seconds) ?? 0) : getSliderState(id).getScaledValue()
}

/** What a synced knob's value reads: the note, and the one really used if it had to fit. Undefined while it is Free. */
export function syncText(id: string): string | undefined {
  const note = noteFor(id)
  if (!note) return id === 'grainPosition' ? milliseconds(freePosition()) : undefined
  if (id === 'grainPosition') return snapText(note)
  if (note.doubled === 0) return lengthName(note.choice)
  const wanted = lengthName(note.choice)
  const used = lengthName(note.choice, note.doubled)
  // "32 → 16 bars", not "32 bars → 16 bars".
  return wanted.endsWith(' bars') && used.endsWith(' bars') ? `${wanted.replace(' bars', '')} → ${used}` : `${wanted} → ${used}`
}

/** Position's knob is a place in the buffer: its range is for one of 6 s (docs/buffer-and-sync.md, "Buffer"). In milliseconds. */
const freePosition = () => (getSliderState('grainPosition').getScaledValue() * bufferSeconds()) / 6

/** Where Position snaps to: "3 × 1/8", "2 bars", or "now". */
function snapText({ choice, doubled, seconds }: Note): string {
  const most = Math.floor((bufferSeconds() / seconds) * (1 + 1e-9))
  const n = Math.min(Math.round(freePosition() / 1000 / seconds), most)
  if (n === 0) return 'now'
  const inBars = (bars[choice - choices.length] ?? 0) * 2 ** doubled
  if (inBars >= 1) return count(n * inBars)
  return `${String(n)} × ${lengthName(choice, doubled)}`
}

/** Calls back when anything a synced value reads has changed, apart from the knob itself. */
export function onSyncChange(listener: () => void): void {
  listeners.add(listener)
}

/**
 * Puts a menu on the value of every knob that can sync. Call before
 * bindParameters, which binds the menus and fills them in.
 */
export function addSyncMenus(root: Document): void {
  for (const [id, sync] of Object.entries(synced)) {
    if (!sync) continue
    for (const output of root.querySelectorAll<HTMLElement>(`output[data-param-value="${id}"]`)) {
      const menu = root.createElement('select')
      menu.className = 'sync'
      menu.dataset.param = sync.menu
      menu.setAttribute('aria-label', sync.name)
      output.classList.add('syncable')
      // The big knob holds its value, and a menu inside a slider can't be
      // reached: it goes after the knob, and the style sheet lays it over.
      const knob = output.closest('.knob')
      if (knob) knob.after(menu)
      else {
        const value = root.createElement('span')
        value.className = 'value'
        output.replaceWith(value)
        value.append(output, menu)
      }
    }
  }
}

/** Follows the tempo and the menus. Call after bindParameters. */
export function bindSync(root: Document): void {
  const show = () => {
    for (const [id, sync] of Object.entries(synced))
      for (const knob of root.querySelectorAll<HTMLElement>(`.knob[data-param="${id}"]`)) {
        const { classList } = knob.closest('.control') ?? knob
        classList.toggle('synced', isSynced(id))
        // Position too, whose knob still chooses the place.
        classList.toggle('on-note', sync !== undefined && getComboBoxState(sync.menu).getChoiceIndex() > 0)
      }
    for (const listener of listeners) listener()
  }

  for (const id of [...syncMenus, 'tapeHeads']) {
    getComboBoxState(id).valueChangedEvent.addListener(show)
    getComboBoxState(id).propertiesChangedEvent.addListener(show)
  }
  getSliderState('grainBuffer').valueChangedEvent.addListener(show)

  window.__JUCE__.backend.addEventListener('meter', (payload) => {
    const { tempo, bar } = payload as Partial<Tempo>
    if (tempo === undefined || bar === undefined || (tempo === now.tempo && bar === now.bar)) return
    now = { tempo, bar }
    show()
  })
  show()
}
