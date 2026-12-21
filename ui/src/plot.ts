// The graph under the Decay knob, and its caption (docs/ui.md, "The graph
// and caption"). Each mode draws what Decay does in it, on a 0 to -60 dB
// scale against time, from the parameters' current values. The curves
// illustrate the mode; they aren't measurements.

import { getSliderState } from './juce/index.js'

/** The values the graph reads, in the parameters' own units. */
export interface PlotValues {
  /** Milliseconds. */
  predelay: number
  /** Seconds. */
  decayTime: number
  /** Hertz; at dampingMax or above, damping is off. */
  damping: number
  dampingMax: number
  modulationDepth: number
  /** Hertz. */
  modulationRate: number
  early: number
  size: number
  spread: number
  balance: number
}

/** SVG path data for each part of the graph; an empty string draws nothing. */
export interface PlotPaths {
  grid: string
  fill: string
  cells: string
  stems: string
  dashed: string
  line: string
  dial: string
  dialBase: string
  /** When the main line reaches -60 dB, in seconds. */
  end: number
}

/** The ids of the parameters the graph reads. */
export const plotParameters = [
  'predelay', 'decayTime', 'damping', 'modulationDepth', 'modulationRate', 'early', 'size', 'spread', 'balance',
] as const

// Moorer's 19-tap Boston Symphony Hall pattern, as in moorerHall
// (Source/modes/Moorers.h): time in seconds, gain.
const moorerTaps: readonly (readonly [number, number])[] = [
  [0, 1], [0.0043, 0.841], [0.0215, 0.504], [0.0225, 0.491], [0.0268, 0.379], [0.027, 0.38], [0.0298, 0.346],
  [0.0458, 0.289], [0.0485, 0.272], [0.0572, 0.192], [0.0587, 0.193], [0.0595, 0.217], [0.0612, 0.181], [0.0707, 0.18],
  [0.0708, 0.181], [0.0726, 0.176], [0.0741, 0.142], [0.0753, 0.167], [0.0797, 0.134],
]

// The drawing area: 252 x 100, 0 dB at the top, -60 dB at the bottom.
const top = 8
const bottom = 92
const left = 8
const right = 244

/** The y of a level in dB, clamped to the graph. */
export function yOf(db: number): number {
  return top + (Math.min(60, Math.max(0, -db)) / 60) * (bottom - top)
}

const fixed = (n: number) => n.toFixed(1)

export function seconds(value: number): string {
  return `${value < 10 ? value.toFixed(2) : value.toFixed(1)} s`
}

function hertz(value: number): string {
  return value >= 1000 ? `${(value / 1000).toFixed(1)} kHz` : `${String(Math.round(value))} Hz`
}

/** D, the Gerzon network's direct gain: 0.8 (1 - Balance) (docs/gerzon.md, "Balance"). */
export function gerzonDirect(balance: number): number {
  return 0.8 * (1 - balance)
}

/**
 * The shortest late tail the Gerzon network can give at this Balance and
 * Size: 3 x 0.1225 s x Size / -log10 D (docs/gerzon.md, "Decay"). 0 at
 * Balance 1, where there is no floor.
 */
export function gerzonFloor(balance: number, size: number): number {
  const d = gerzonDirect(balance)
  return d > 1e-3 ? (3 * 0.1225 * size) / -Math.log10(d) : 0
}

/**
 * The early slope, for the drawing only: the measured 4.2, 1.5 and 1.0 s at
 * Balance 0, 0.5 and 1, joined by straight lines and scaled by Size.
 */
export function gerzonEarly(balance: number, size: number): number {
  const b = Math.min(1, Math.max(0, balance))
  const t = b >= 0.5 ? 1.5 - (b - 0.5) : 4.2 - (2.7 * b) / 0.5
  return t * size
}

function dampingOn(v: PlotValues): boolean {
  return v.damping < v.dampingMax * 0.9995
}

/** A curve of level (dB) against time, from t0 to t1, across x0..x1 for 0..tMax seconds. */
function curve(level: (t: number) => number, t0: number, t1: number, x0: number, x1: number, tMax: number) {
  const xOf = (t: number) => x0 + (t / tMax) * (x1 - x0)
  const points: string[] = []
  for (let i = 0; i <= 120; i++) {
    const t = t0 + ((t1 - t0) * i) / 120
    points.push(`${fixed(xOf(t))} ${fixed(yOf(level(t)))}`)
  }
  return { d: `M${points.join(' L')}`, xOf }
}

const gridLines = (x0: number, x1: number) =>
  [-20, -40].map((db) => `M${String(x0)} ${fixed(yOf(db))} H${String(x1)}`).join(' ')

/** The graph's paths for a mode. */
export function plot(mode: string, v: PlotValues): PlotPaths {
  const p: PlotPaths = { grid: '', fill: '', cells: '', stems: '', dashed: '', line: '', dial: '', dialBase: '', end: 0 }
  const pd = v.predelay / 1000
  const t = v.decayTime
  const tMax = Math.max(0.5, (pd + t) * 1.1)
  const decay = (from: number) => (time: number) => (-60 * (time - from)) / t

  if (mode === 'moorer') {
    p.grid = `${gridLines(left, 96)} ${gridLines(112, right)}`
    if (v.early > 0)
      p.stems = moorerTaps
        .map(([time, gain]) => {
          const x = left + ((pd + time) / (pd + 0.1)) * (96 - left)
          return `M${fixed(x)} ${String(bottom)} V${fixed(bottom - gain * v.early * (bottom - top))}`
        })
        .join(' ')
    p.line = curve(decay(pd), pd, pd + t, 112, right, tMax).d
    p.end = pd + t
  } else if (mode === 'fdn') {
    // The 16 x 16 Hadamard matrix: a square where the sign is +.
    const cells: string[] = []
    for (let i = 0; i < 16; i++)
      for (let j = 0; j < 16; j++) {
        let k = i & j
        let ones = 0
        while (k) {
          ones += k & 1
          k >>= 1
        }
        if (ones % 2 === 0) cells.push(`M${String(10 + j * 5)} ${String(10 + i * 5)} h4 v4 h-4 Z`)
      }
    p.cells = cells.join(' ')
    p.grid = gridLines(104, right)
    p.line = curve(decay(pd), pd, pd + t, 104, right, tMax).d
    // The highs at the Damping frequency decay in half the time (docs/fdn.md, "Damping").
    if (dampingOn(v)) p.dashed = curve((time) => (-120 * (time - pd)) / t, pd, pd + t / 2, 104, right, tMax).d
    p.end = pd + t
  } else if (mode === 'gerzon') {
    const early = gerzonEarly(v.balance, v.size)
    const late = Math.max(t, gerzonFloor(v.balance, v.size))
    const knee = early / 6 // where the early slope has fallen 10 dB
    const end = pd + knee + (late * 50) / 60
    const c = curve(
      (time) => {
        const u = time - pd
        return u < knee ? (-60 * u) / early : -10 - (60 * (u - knee)) / late
      },
      pd, end, left, 168, Math.max(0.5, end * 1.08),
    )
    p.grid = gridLines(left, 168)
    p.line = c.d
    const d = gerzonDirect(v.balance)
    if (d > 1e-3) p.stems = `M${fixed(c.xOf(pd))} ${String(bottom)} V${fixed(yOf(20 * Math.log10(d)))}`
    // The dial: the short unit's angle, Spread x 45 degrees.
    const theta = (v.spread * 45 * Math.PI) / 180
    const cx = 180
    const cy = 90
    const r = 64
    const ex = fixed(cx + r * Math.cos(theta))
    const ey = fixed(cy - r * Math.sin(theta))
    p.dialBase = `M${String(cx)} ${String(cy)} H${String(cx + r)} M${String(cx)} ${String(cy)} L${fixed(cx + r * Math.SQRT1_2)} ${fixed(cy - r * Math.SQRT1_2)}`
    p.dial = `M${String(cx)} ${String(cy)} L${ex} ${ey} M${String(cx + r)} ${String(cy)} A${String(r)} ${String(r)} 0 0 0 ${ex} ${ey}`
    p.end = end
  } else {
    // The plate: its decay, with a wobble for the tank's modulation that fades with the tail.
    const wobble = (time: number) =>
      v.modulationDepth * 3 * Math.sin(2 * Math.PI * v.modulationRate * time) * (1 - (time - pd) / t)
    const c = curve((time) => decay(pd)(time) + wobble(time), pd, pd + t, left, right, tMax)
    p.grid = gridLines(left, right)
    p.line = c.d
    p.fill = `${c.d} L${fixed(c.xOf(pd + t))} ${String(bottom)} L${fixed(c.xOf(pd))} ${String(bottom)} Z`
    p.end = pd + t
  }
  return p
}

/** The line under the graph. */
export function caption(mode: string, v: PlotValues): string {
  if (mode === 'moorer') return '19 early taps × Early, then the combs’ tail'
  if (mode === 'fdn')
    return dampingOn(v)
      ? `Highs at ${hertz(v.damping)} fade in ${seconds(v.decayTime / 2)}`
      : 'Damping off: every frequency fades alike'
  if (mode === 'gerzon') {
    const floor = gerzonFloor(v.balance, v.size)
    return v.decayTime < floor
      ? `Below this Balance’s floor: the tail is ${seconds(floor)}`
      : 'Fixed start, then the late tail · dial: Spread'
  }
  return 'The wobble is the tank’s modulation'
}

/**
 * Draws the graph into `svg` (its paths marked data-part) and the caption
 * into `text`, now and whenever a value it reads changes. Returns the redraw,
 * for a change of mode.
 */
export function bindPlot(svg: Element, text: HTMLElement, mode: () => string, dampingMax: number): () => void {
  const states = Object.fromEntries(plotParameters.map((id) => [id, getSliderState(id)]))
  const values = (): PlotValues => {
    const value = (id: (typeof plotParameters)[number]) => states[id]?.getScaledValue() ?? 0
    return {
      predelay: value('predelay'), decayTime: value('decayTime'), damping: value('damping'), dampingMax,
      modulationDepth: value('modulationDepth'), modulationRate: value('modulationRate'), early: value('early'),
      size: value('size'), spread: value('spread'), balance: value('balance'),
    }
  }

  const draw = () => {
    const v = values()
    const paths = plot(mode(), v)
    for (const part of svg.querySelectorAll('[data-part]')) {
      const name = part.getAttribute('data-part') as keyof PlotPaths
      const d = paths[name]
      part.setAttribute('d', typeof d === 'string' ? d : '')
    }
    text.textContent = caption(mode(), v)
  }

  for (const state of Object.values(states)) {
    state.valueChangedEvent.addListener(draw)
    state.propertiesChangedEvent.addListener(draw)
  }
  draw()
  return draw
}
