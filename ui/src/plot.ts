// The graph under the Decay knob, and its caption (docs/ui.md, "The graph
// and caption"). Each algorithm draws what Decay does in it, on a 0 to -60 dB
// scale against time, from the parameters' current values. The curves
// illustrate the algorithm; they aren't measurements.

import { getComboBoxState, getSliderState, getToggleState } from './juce/index.js'
import { styleAt, type Style } from './styles'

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
  /** The tape echo's: the Heads choice's index, and the rest in their own units. */
  heads: number
  repeatRate: number
  intensity: number
  echoLevel: number
  springLevel: number
  /** Decibels. */
  bass: number
  treble: number
  /** The spectral algorithm's: Warp, Shift in semitones, and Refresh. */
  warp: number
  shift: number
  refresh: number
  /** The resonator's: a MIDI note number, and the rest 0 to 1. */
  pitch: number
  structure: number
  brightness: number
  position: number
  /** The ambient algorithm's: Decay and Bloom in seconds, and Shimmer 0 to 1. */
  ambientDecay: number
  bloom: number
  shimmer: number
  hold: boolean
  /** While held, half the tank stays live (docs/expanse.md, "Play over"). */
  playOver: boolean
  /** Expanse's: Decay and Delay in seconds, the rest 0 to 1. */
  expanseDecay: number
  /** The Style menu's index. */
  style: number
  expanseDelay: number
  expanseWarp: number
  density: number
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
  'repeatRate', 'intensity', 'echoLevel', 'springLevel', 'bass', 'treble',
  'spectralWarp', 'spectralShift', 'spectralRefresh', 'resonatorPitch', 'resonatorStructure', 'resonatorBrightness', 'resonatorPosition',
  'ambientDecay', 'ambientBloom', 'ambientShimmer',
  'expanseDecay', 'expanseDelay', 'expanseWarp', 'expanseDensity',
] as const

// The tape echo, as in tapeEcho (Source/algorithms/TapeEchoes.h) and headChoices
// (Source/dsp/TapeEcho.h): each head's delay at the fastest speed, in
// seconds; the slowest speed takes head 1 to 177 ms.
export const tapeHeadDelays = [0.069, 0.131, 0.189] as const
const tapeSpeedRange = 0.177 / 0.069
/** The heads each Heads choice plays, by index, and the choice's name. */
export const tapeHeadChoices: readonly (readonly [string, readonly number[]])[] = [
  ['1', [0]], ['2', [1]], ['3', [2]], ['1+2', [0, 1]], ['2+3', [1, 2]], ['1+3', [0, 2]], ['1+2+3', [0, 1, 2]],
]
/** How long the graph shows of the tape echo, in seconds, and how long the springs ring. */
const tapeWindow = 2
const springDecay = 2

/** A head's delay at a Repeat rate: the speed is v_min (v_max / v_min)^rate (docs/tape-echo.md, "Speeds and heads"). */
export function headDelay(head: number, repeatRate: number): number {
  const rate = Math.min(1, Math.max(0, repeatRate))
  return (tapeHeadDelays[head] ?? 0) * tapeSpeedRange ** (1 - rate)
}

/**
 * What a repeat keeps each pass: 1.5 x Intensity times the larger shelf's
 * gain, at least 1. At 1 or more the loop sustains itself (as gainPerPass
 * in Source/dsp/TapeEcho.h).
 */
export function tapeGainPerPass(intensity: number, bass: number, treble: number): number {
  return 1.5 * intensity * Math.max(1, 10 ** (bass / 20), 10 ** (treble / 20))
}

function tapeHeads(v: PlotValues): readonly [string, readonly number[]] {
  return tapeHeadChoices[Math.min(6, Math.max(0, Math.round(v.heads)))] ?? ['1', [0]]
}

/**
 * The echo train over the graph's window, in 1 ms steps: an impulse goes
 * onto the tape, every chosen head plays it back, and the loop records the
 * heads' sum times the gain per pass over the number of heads (docs/tape-echo.md,
 * "The loop"). Returns the output level at each step.
 */
export function echoTrain(v: PlotValues, step = 0.001): number[] {
  const [, heads] = tapeHeads(v)
  const g = tapeGainPerPass(v.intensity, v.bass, v.treble) / heads.length
  const delays = heads.map((head) => Math.round(headDelay(head, v.repeatRate) / step))
  const n = Math.round(tapeWindow / step)
  const recorded = new Array<number>(n + 1).fill(0)
  const out = new Array<number>(n + 1).fill(0)
  recorded[0] = 1
  for (let i = 1; i <= n; i++) {
    let sum = 0
    for (const d of delays) if (i >= d) sum += recorded[i - d] ?? 0
    out[i] = sum
    recorded[i] = g * sum
  }
  return out
}

// Moorer's 19-tap Boston Symphony Hall pattern, as in moorerHall
// (Source/algorithms/Moorers.h): time in seconds, gain.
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

/** The spectral algorithm's bars, and how late its sound comes: a frame of 4096 samples at 48 kHz. */
const spectralBars = 24
const spectralLatency = 4096 / 48000

/** Where a frequency goes, both as shares of half the sample rate (docs/clouds-rings-beads.md, "Spectral algorithm"). */
export function warped(u: number, warp: number, shift: number): number {
  return 2 ** (shift / 12) * u ** (2 ** (-warp / 2))
}

/** How much each gap between the resonator's partials grows by: stiffnessFor in Source/dsp/Resonator.h. */
export function stiffness(structure: number): number {
  const g = Math.min(1, Math.max(0, structure))
  if (g < 0.25) return -(0.25 - g) * 0.25
  if (g < 0.3) return 0
  if (g < 0.9) return 0.01 * 10 ** (((g - 0.3) / 0.6) * 2.005) - 0.01
  return 1.5 - 0.5 * Math.cos(((g - 0.9) / 0.1) ** 2 * Math.PI)
}

/** The resonator's partials below 20 kHz: each one's frequency, and its strength from Position and Brightness. */
export function partials(v: PlotValues): { frequency: number; level: number }[] {
  const f0 = 440 * 2 ** ((v.pitch - 69) / 12)
  let gap = stiffness(v.structure)
  let stretch = 1
  const found: { frequency: number; level: number }[] = []
  for (let i = 1; i <= 64; i++) {
    const frequency = i * f0 * stretch
    if (frequency < 20000)
      found.push({ frequency, level: Math.abs(Math.cos(Math.PI * i * v.position)) * (0.85 + 0.15 * v.brightness) ** (i - 1) })
    stretch += gap
    gap *= gap < 0 ? 0.93 : 0.98
  }
  return found
}

/** A MIDI note number as a name and cents: 48 is "C3", 48.2 "C3 +20". */
export function noteName(value: number): string {
  const cents = Math.round(value * 100)
  const note = Math.round(cents / 100)
  const off = cents - note * 100
  const name = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'][((note % 12) + 12) % 12] ?? ''
  return `${name}${String(Math.floor(note / 12) - 1)}${off === 0 ? '' : ` ${off > 0 ? '+' : '−'}${String(Math.abs(off))}`}`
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

/**
 * How much of the ambient algorithm's tail has climbed after some seconds in the
 * tank: each pass, 135 ms on average, moves up to an eighth of what is left
 * (docs/ambient.md, "Shimmer").
 */
export function climbed(shimmer: number, size: number, time: number): number {
  const eachPass = Math.sin((shimmer * Math.PI) / 2) ** 2 / 8
  return 1 - (1 - eachPass) ** (Math.max(0, time) / (0.135 * size))
}

// How much Expanse's output listens across: expanse in Source/algorithms/Expanses.h.
const expanseAcross = 2.5
/** The graph shows this many Delays of Expanse, in steps of a 60th of one; Swell takes longer to rise. */
const expanseDelays = (style: Style) => (style.swell > 0 ? 6 : 4)
const expanseSteps = 60
/** The longest swell, in seconds. */
const longestSwell = 4
const swellLength = (style: Style, v: PlotValues) => Math.min(style.swell, longestSwell / v.expanseDelay)

/** What goes into Expanse's lines for a click, step by step: the click, a pair, or a swell. */
function expanseEntry(style: Style, v: PlotValues): number[] {
  if (style.swell > 0) {
    const steps = Math.max(1, Math.round(swellLength(style, v) * expanseSteps))
    const power = Math.sqrt(((steps + 1) * (2 * steps + 1)) / (6 * steps))
    // Uneven signs, as the swell's taps have, so that they don't pile up.
    return Array.from({ length: steps + 1 }, (_, n) => ((Math.sin(n * n * 1.7) < 0 ? -1 : 1) * n) / steps / power)
  }
  const entry = [1 / Math.hypot(1, style.twinLevel)]
  if (style.twin > 0) entry[Math.round(style.twin * expanseSteps)] = style.twinLevel / Math.hypot(1, style.twinLevel)
  return entry
}

const sign = (row: number, column: number) => {
  let bits = row & column
  let ones = 0
  for (; bits; bits >>= 1) ones += bits & 1
  return ones % 2 ? -1 : 1
}

/**
 * The level of Expanse's echoes of a click, step by step, the louder side of
 * the two: a small copy of the network in Source/dsp/Expanse.h, without its
 * smear, motion and colour.
 */
export function expanseEchoes(v: PlotValues): number[] {
  const style = styleAt(v.style)
  const steps = expanseDelays(style) * expanseSteps
  // The matrix's angles within a side's first four lines, its last four, and
  // between the two. Halved, only the echo mixes with nothing.
  const mixed = (v.density * Math.PI) / 4
  const [first, second, joint] = style.halves ? [0, Math.PI / 4, 0] : [mixed, mixed, mixed]
  const lines = [0, 1].flatMap((side) => {
    const still = [...Array(8).keys()].map((j) =>
      [1, 2, 4].reduce((share, bit) => {
        const angle = bit === 4 ? joint : j < 4 ? first : second
        return share * (j & bit ? Math.sin(angle / 2) : Math.cos(angle / 2))
      }, 1))
    const raw = still.map((_, j) => sign(side ? 5 : 3, j))
    const along = raw.reduce((sum, x, j) => sum + x * (still[j] ?? 0), 0)
    const other = raw.map((x, j) => x - along * (still[j] ?? 0))
    const across = (expanseAcross * Math.sin(2 * mixed)) / Math.hypot(...other)
    return still.map((share, j) => {
      const ratio = (style.ratios[side]?.[j] ?? 1) ** v.expanseWarp
      const reverb = style.halves && j >= 4
      return {
        side, j,
        enter: reverb ? 0 : share,
        hear: reverb ? Math.sin((v.density * Math.PI) / 2) * sign(1, j) : style.halves ? share : share + across * (other[j] ?? 0),
        sent: reverb ? 0.5 : 0,
        length: Math.max(1, Math.round(ratio * expanseSteps)),
        gain: 10 ** ((-3 * ratio * v.expanseDelay) / (reverb ? v.expanseDecay / 4 : v.expanseDecay)),
        buffer: new Float64Array(steps + 1),
      }
    })
  })

  const entry = expanseEntry(style, v)
  const out: number[] = []
  for (let n = 0; n <= steps; n++) {
    const heard = [0, 0]
    const x = lines.map((line) => {
      const y = n >= line.length ? line.gain * (line.buffer[n - line.length] ?? 0) : 0
      heard[line.side] = (heard[line.side] ?? 0) + line.hear * y
      return y
    })
    const echo = [x[0] ?? 0, x[8] ?? 0]
    for (const bit of [1, 2, 4])
      for (let i = 0; i < 16; i++)
        if (!(i & bit)) {
          const angle = bit === 4 ? joint : (i & 4) === 0 ? first : second
          const [c, s] = [Math.cos(angle), Math.sin(angle)]
          const [a, b] = [x[i] ?? 0, x[i | bit] ?? 0]
          x[i] = c * a + s * b
          x[i | bit] = s * a - c * b
        }
    // The sides swap, and the sound comes in; halved, so do the echoes.
    for (const line of lines)
      line.buffer[n] = (x[(1 - line.side) * 8 + line.j] ?? 0) + line.enter * (entry[n] ?? 0) + line.sent * (echo[line.side] ?? 0)
    out.push(Math.max(Math.abs(heard[0] ?? 0), Math.abs(heard[1] ?? 0)))
  }
  return out
}

/** A span of time as the captions read it: "600 ms", "1.20 s". */
const span = (time: number) => (time < 0.9995 ? `${String(Math.round(time * 1000))} ms` : seconds(time))

/** The graph's paths for an algorithm. */
export function plot(algorithm: string, v: PlotValues): PlotPaths {
  const p: PlotPaths = { grid: '', fill: '', cells: '', stems: '', dashed: '', line: '', dial: '', dialBase: '', end: 0 }
  const pd = v.predelay / 1000
  const t = v.decayTime
  const tMax = Math.max(0.5, (pd + t) * 1.1)
  const decay = (from: number) => (time: number) => (-60 * (time - from)) / t

  if (algorithm === 'moorer') {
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
  } else if (algorithm === 'fdn') {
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
  } else if (algorithm === 'gerzon') {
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
  } else if (algorithm === 'tape-echo') {
    // Each repeat a stem at its time, scaled by Echo; the springs a faint
    // wash under them, scaled by Spring, fading over their 2 s.
    const xOf = (time: number) => left + (time / tapeWindow) * (right - left)
    p.grid = gridLines(left, right)
    const train = echoTrain(v)
    const stems: string[] = []
    train.forEach((level, i) => {
      const db = 20 * Math.log10(v.echoLevel * level)
      const time = pd + i * 0.001
      if (db > -60 && time <= tapeWindow) stems.push(`M${fixed(xOf(time))} ${String(bottom)} V${fixed(yOf(db))}`)
    })
    p.stems = stems.join(' ')
    if (v.springLevel > 1e-3) {
      const start = 20 * Math.log10(v.springLevel)
      const end = Math.min(tapeWindow, pd + springDecay)
      if (end > pd) {
        const c = curve((time) => start - (60 * (time - pd)) / springDecay, pd, end, left, right, tapeWindow)
        p.fill = `${c.d} L${fixed(c.xOf(end))} ${String(bottom)} L${fixed(c.xOf(pd))} ${String(bottom)} Z`
      }
    }
    const g = tapeGainPerPass(v.intensity, v.bass, v.treble)
    const [, heads] = tapeHeads(v)
    const longest = Math.max(...heads.map((head) => headDelay(head, v.repeatRate)))
    p.end = g >= 1 ? Infinity : pd + longest * Math.max(1, g > 1e-6 ? 3 / -Math.log10(g) : 1)
  } else if (algorithm === 'spectral') {
    // A falling spectrum of bars, each moved to where Warp and Shift take it.
    const width = (right - left) / spectralBars
    const bars: string[] = []
    for (let i = 0; i < spectralBars; i++) {
      const u = warped((i + 0.5) / spectralBars, v.warp, v.shift)
      const x = left + u * (right - left) - width / 2
      const height = (1 - (0.85 * i) / (spectralBars - 1)) * (bottom - top)
      if (x + width - 3 <= right) bars.push(`M${fixed(Math.max(left, x))} ${String(bottom)} v${fixed(-height)} h${fixed(width - 3)} v${fixed(height)} Z`)
    }
    p.cells = bars.join(' ')
    p.grid = gridLines(left, right)
    p.end = v.refresh > 0 ? pd + spectralLatency + t / v.refresh : Infinity
  } else if (algorithm === 'resonator') {
    // Each partial at its frequency, 20 Hz to 20 kHz, evenly by octave.
    p.stems = partials(v)
      .map(({ frequency, level }) => {
        const x = left + (Math.log(frequency / 20) / Math.log(1000)) * (right - left)
        return `M${fixed(x)} ${String(bottom)} V${fixed(bottom - Math.max(0.02, level) * (bottom - top))}`
      })
      .join(' ')
    p.grid = [100, 1000, 10000]
      .map((f) => `M${fixed(left + (Math.log(f / 20) / Math.log(1000)) * (right - left))} ${String(top)} V${String(bottom)}`)
      .join(' ')
    p.end = pd + t
  } else if (algorithm === 'ambient') {
    // The taps' gains rise in a straight line, so the power gathered rises
    // with the cube of the time; then it falls, or is held.
    const peak = pd + v.bloom
    const until = peak + v.ambientDecay
    const longest = Math.max(0.5, until * 1.1)
    const level = (time: number) => {
      if (time < peak) return Math.max(-60, 30 * Math.log10(Math.max(0.001, (time - pd) / v.bloom)))
      return v.hold ? 0 : (-60 * (time - peak)) / v.ambientDecay
    }
    // Two pieces, so that a short swell is still drawn as one.
    const swell = curve(level, pd, peak, left, right, longest)
    const tail = curve(level, peak, until, left, right, longest)
    p.grid = gridLines(left, right)
    p.line = `${swell.d} L${tail.d.slice(1)}`
    p.fill = `${p.line} L${fixed(tail.xOf(until))} ${String(bottom)} L${fixed(tail.xOf(pd))} ${String(bottom)} Z`
    if (v.shimmer > 0 && !v.hold)
      p.dashed = curve((time) => Math.max(-60, level(time) + 10 * Math.log10(Math.max(1e-6, climbed(v.shimmer, v.size, time - pd)))), pd, until, left, right, longest).d
    p.end = v.hold ? Infinity : until
  } else if (algorithm === 'expanse') {
    // The first echoes of a click, a stem each, under the line of the decay.
    const window = pd + expanseDelays(styleAt(v.style)) * v.expanseDelay
    const xOf = (time: number) => left + (time / window) * (right - left)
    const echoes = expanseEchoes(v)
    p.stems = echoes
      .map((_, n) => {
        // Three steps a stem, so that a wash still shows its echoes.
        const level = n % 3 ? 0 : Math.max(...echoes.slice(n, n + 3))
        const db = 20 * Math.log10(Math.max(1e-6, level))
        return db > -50 ? `M${fixed(xOf(pd + (n / expanseSteps) * v.expanseDelay))} ${String(bottom)} V${fixed(yOf(db))}` : ''
      })
      .filter((d) => d !== '')
      .join(' ')
    p.line = curve((time) => (-60 * (time - pd)) / v.expanseDecay, pd, window, left, right, window).d
    p.grid = gridLines(left, right)
    p.end = pd + v.expanseDecay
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
export function caption(algorithm: string, v: PlotValues): string {
  if (algorithm === 'moorer') return '19 early taps × Early, then the combs’ tail'
  if (algorithm === 'fdn')
    return dampingOn(v)
      ? `Highs at ${hertz(v.damping)} fade in ${seconds(v.decayTime / 2)}`
      : 'Damping off: every frequency fades alike'
  if (algorithm === 'gerzon') {
    const floor = gerzonFloor(v.balance, v.size)
    return v.decayTime < floor
      ? `Below this Balance’s floor: the tail is ${seconds(floor)}`
      : 'Fixed start, then the late tail · dial: Spread'
  }
  if (algorithm === 'tape-echo') {
    const g = tapeGainPerPass(v.intensity, v.bass, v.treble)
    const [name] = tapeHeads(v)
    if (g >= 1) return 'Past the threshold: the loop sustains itself'
    if (g < 1e-3) return `Heads ${name} · one repeat each`
    return `Heads ${name} · each repeat −${(-20 * Math.log10(g)).toFixed(1)} dB`
  }
  if (algorithm === 'spectral')
    return v.refresh > 0 ? 'Every bin fades on its own · 85 ms behind' : 'Held: nothing new gets in'
  if (algorithm === 'resonator') {
    const count = partials(v).length
    return `${String(count)} partial${count === 1 ? '' : 's'} on ${noteName(v.pitch)}`
  }
  if (algorithm === 'ambient') {
    if (v.hold) return v.playOver ? 'Held: play over it' : 'Held: nothing new gets in'
    const swells = v.bloom < 0.005 ? 'Starts at once' : `Swells for ${seconds(v.bloom)}`
    return `${swells}, then fades over ${seconds(v.ambientDecay)}`
  }
  if (algorithm === 'expanse') {
    const style = styleAt(v.style)
    const gone = `gone in ${seconds(v.expanseDecay)}`
    // Measured: the peak comes about nine tenths of a Delay after the swell's end.
    if (style.swell > 0) return `Loudest after ${((swellLength(style, v) + 0.9) * v.expanseDelay).toFixed(1)} s, ${gone}`
    if (style.twin > 0) return `Pairs ${span(style.twin * v.expanseDelay)} apart, every ${span(v.expanseDelay)}`
    if (style.halves && v.density >= 0.005) return `An echo every ${span(v.expanseDelay)}, each in a reverb`
    if (v.expanseWarp < 0.005 || v.density < 0.005 || style.halves) return `An echo every ${span(v.expanseDelay)}, fading over ${seconds(v.expanseDecay)}`
    const from = span(v.expanseDelay * ((style.ratios[0]?.[7] ?? 1) ** v.expanseWarp))
    const to = span(v.expanseDelay)
    const start = from.endsWith(' ms') === to.endsWith(' ms') ? from.replace(/ m?s$/, '') : from
    return `Echoes at ${start} to ${to}, ${gone}`
  }
  return 'The wobble is the tank’s modulation'
}

/**
 * Draws the graph into `svg` (its paths marked data-part) and the caption
 * into `text`, now and whenever a value it reads changes. Returns the redraw,
 * for a change of algorithm.
 */
export function bindPlot(svg: Element, text: HTMLElement, algorithm: () => string, dampingMax: number): () => void {
  const states = Object.fromEntries(plotParameters.map((id) => [id, getSliderState(id)]))
  const heads = getComboBoxState('tapeHeads')
  const style = getComboBoxState('expanseStyle')
  const hold = getToggleState('ambientHold')
  const playOver = getToggleState('ambientPlayOver')
  const values = (): PlotValues => {
    const value = (id: (typeof plotParameters)[number]) => states[id]?.getScaledValue() ?? 0
    return {
      predelay: value('predelay'), decayTime: value('decayTime'), damping: value('damping'), dampingMax,
      modulationDepth: value('modulationDepth'), modulationRate: value('modulationRate'), early: value('early'),
      size: value('size'), spread: value('spread'), balance: value('balance'),
      heads: heads.getChoiceIndex(), repeatRate: value('repeatRate'), intensity: value('intensity'),
      echoLevel: value('echoLevel'), springLevel: value('springLevel'), bass: value('bass'), treble: value('treble'),
      warp: value('spectralWarp'), shift: value('spectralShift'), refresh: value('spectralRefresh'),
      pitch: value('resonatorPitch'), structure: value('resonatorStructure'),
      brightness: value('resonatorBrightness'), position: value('resonatorPosition'),
      ambientDecay: value('ambientDecay'), bloom: value('ambientBloom'), shimmer: value('ambientShimmer'),
      hold: hold.getValue(), playOver: playOver.getValue(),
      style: style.getChoiceIndex(), expanseDecay: value('expanseDecay'), expanseDelay: value('expanseDelay'),
      expanseWarp: value('expanseWarp'), density: value('expanseDensity'),
    }
  }

  const draw = () => {
    const v = values()
    const paths = plot(algorithm(), v)
    for (const part of svg.querySelectorAll('[data-part]')) {
      const name = part.getAttribute('data-part') as keyof PlotPaths
      const d = paths[name]
      part.setAttribute('d', typeof d === 'string' ? d : '')
    }
    text.textContent = caption(algorithm(), v)
  }

  for (const state of [...Object.values(states), heads, style, hold, playOver]) {
    state.valueChangedEvent.addListener(draw)
    state.propertiesChangedEvent.addListener(draw)
  }
  draw()
  return draw
}
