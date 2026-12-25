// The graph under Decay, as plain functions of the values (docs/ui.md,
// "The graph and caption").

import { describe, expect, test } from 'vitest'
import { caption, climbed, echoTrain, expanseEchoes, gerzonFloor, noteName, partials, plot, tapeGainPerPass, type PlotValues, warped, yOf } from '../src/plot'
import { headDelay } from '../src/tape'

const defaults: PlotValues = {
  predelay: 0, decayTime: 2, damping: 18000, dampingMax: 20000, modulationDepth: 0.5, modulationRate: 1,
  early: 1, size: 1, spread: 0.5, balance: 1,
  heads: 0, repeatRate: 0.5, intensity: 0.3, echoLevel: 0.5, springLevel: 0.3, bass: 0, treble: 0,
  warp: 0, shift: 0, refresh: 1, pitch: 48, structure: 0.28, brightness: 0.5, position: 0.3,
  ambientDecay: 12, bloom: 0.8, shimmer: 0.25, hold: false, playOver: false,
  style: 0, expanseDecay: 20, expanseDelay: 0.6, expanseWarp: 0.6, density: 0.8,
}

/** The last point of a path, as numbers. */
function lastPoint(d: string): [number, number] {
  const numbers = d.match(/-?\d+(\.\d+)?/g)?.map(Number) ?? []
  return [numbers[numbers.length - 2] ?? NaN, numbers[numbers.length - 1] ?? NaN]
}

const count = (d: string) => (d.match(/M/g) ?? []).length

describe('plot', () => {
  test.each(['plate', 'moorer', 'fdn'])('the %s line reaches -60 dB at Predelay + Decay', (algorithm) => {
    const v = { ...defaults, predelay: 120, decayTime: 3 }
    const p = plot(algorithm, v)
    expect(p.end).toBeCloseTo(0.12 + 3, 9)
    expect(lastPoint(p.line)[1]).toBeCloseTo(yOf(-60), 1)
  })

  test('the Gerzon line reaches -60 dB after its fixed start and the late tail', () => {
    const p = plot('gerzon', { ...defaults, decayTime: 4 })
    // Balance 1, Size 1: an early slope of 1 s, so the knee is at 1/6 s; then 50 dB at 4 s per 60.
    expect(p.end).toBeCloseTo(1 / 6 + (4 * 50) / 60, 9)
    expect(lastPoint(p.line)[1]).toBeCloseTo(yOf(-60), 1)
  })

  test('Moorer draws its 19 taps, and none at Early 0', () => {
    expect(count(plot('moorer', defaults).stems)).toBe(19)
    expect(plot('moorer', { ...defaults, early: 0 }).stems).toBe('')
  })

  test('the FDN draws the highs dashed only while Damping is on', () => {
    expect(plot('fdn', defaults).dashed).not.toBe('')
    expect(plot('fdn', { ...defaults, damping: 20000 }).dashed).toBe('')
  })

  test('the FDN draws the Hadamard matrix: half its 256 signs are +', () => {
    expect(count(plot('fdn', defaults).cells)).toBe(136)
  })

  test('Gerzon draws the dry part only below Balance 1, and always the Spread dial', () => {
    expect(plot('gerzon', defaults).stems).toBe('')
    expect(count(plot('gerzon', { ...defaults, balance: 0.5 }).stems)).toBe(1)
    expect(plot('gerzon', defaults).dial).toMatch(/A64 64/)
  })

  test('the plate fills under its line and draws no other algorithm\'s parts', () => {
    const p = plot('plate', defaults)
    expect(p.fill).toMatch(/Z$/)
    expect([p.cells, p.stems, p.dashed, p.dial]).toEqual(['', '', '', ''])
  })
})

describe('the tape echo', () => {
  /** The x of each stem, in order. */
  const stemXs = (d: string) => [...d.matchAll(/M(-?[\d.]+) /g)].map((m) => Number(m[1]))
  const xAt = (time: number) => 8 + (time / 2) * (244 - 8)

  test('a head\'s delay runs from 177 ms at Repeat rate 0 to 69 ms at 1, as the processor\'s speeds give', () => {
    expect(headDelay(0, 0)).toBeCloseTo((0.069 * 0.4) / 0.156, 9)
    expect(headDelay(0, 1)).toBeCloseTo(0.069, 9)
    expect(headDelay(2, 1)).toBeCloseTo(0.189, 9)
    expect(headDelay(0, 0.5)).toBeCloseTo(Math.sqrt(0.069 * 0.069 * 0.4 / 0.156), 9)
  })

  test('the loop gain is 1.5 x Intensity, raised by a boosting shelf only', () => {
    expect(tapeGainPerPass(0.3, 0, 0)).toBeCloseTo(0.45, 9)
    expect(tapeGainPerPass(0.3, -10, -10)).toBeCloseTo(0.45, 9)
    expect(tapeGainPerPass(0.3, 0, 6)).toBeCloseTo(0.45 * 10 ** 0.3, 9)
  })

  test('at Intensity 0 there is one stem per chosen head, at its delay', () => {
    const v = { ...defaults, intensity: 0, heads: 5 } // 1+3
    const xs = stemXs(plot('tape-echo', v).stems)
    expect(xs).toHaveLength(2)
    expect(xs[0]).toBeCloseTo(xAt(Math.round(headDelay(0, 0.5) * 1000) / 1000), 1)
    expect(xs[1]).toBeCloseTo(xAt(Math.round(headDelay(2, 0.5) * 1000) / 1000), 1)
  })

  test('each pass is the gain per pass quieter: one head\'s repeats fall by it', () => {
    const train = echoTrain(defaults)
    const d = Math.round(headDelay(0, 0.5) * 1000)
    expect(train[d]).toBeCloseTo(1, 9)
    expect(train[2 * d]).toBeCloseTo(0.45, 9)
    expect(train[3 * d]).toBeCloseTo(0.45 ** 2, 9)
  })

  test('the springs draw a wash only when Spring is up', () => {
    expect(plot('tape-echo', defaults).fill).toMatch(/Z$/)
    expect(plot('tape-echo', { ...defaults, springLevel: 0 }).fill).toBe('')
  })

  test('the tail ends after the longest head\'s repeats fall 60 dB, and never past the threshold', () => {
    const p = plot('tape-echo', defaults)
    expect(p.end).toBeCloseTo(headDelay(0, 0.5) * (3 / -Math.log10(0.45)), 9)
    expect(plot('tape-echo', { ...defaults, intensity: 0.7 }).end).toBe(Infinity)
  })

  test('the caption gives the heads and each repeat\'s drop, or says the loop sustains itself', () => {
    expect(caption('tape-echo', defaults)).toBe('Heads 1 · each repeat −6.9 dB')
    expect(caption('tape-echo', { ...defaults, heads: 5 })).toBe('Heads 1+3 · each repeat −6.9 dB')
    expect(caption('tape-echo', { ...defaults, intensity: 0 })).toBe('Heads 1 · one repeat each')
    expect(caption('tape-echo', { ...defaults, intensity: 2 / 3 })).toBe('Past the threshold: the loop sustains itself')
    expect(caption('tape-echo', { ...defaults, intensity: 0.6, treble: 3 })).toBe('Past the threshold: the loop sustains itself')
  })
})

describe('the Gerzon floor', () => {
  // 3 x 0.1225 s x Size / -log10 D, D = 0.8 (1 - Balance): docs/gerzon.md, "Decay".
  test('is 3.79 s at Balance 0, 0.92 s at 0.5 and none at 1, at Size 1', () => {
    expect(gerzonFloor(0, 1)).toBeCloseTo(3.792, 3)
    expect(gerzonFloor(0.5, 1)).toBeCloseTo(0.9235, 3)
    expect(gerzonFloor(1, 1)).toBe(0)
  })

  test('scales with Size', () => {
    expect(gerzonFloor(0.5, 1.5)).toBeCloseTo(1.385, 3)
  })
})

describe('caption', () => {
  test('each algorithm\'s line', () => {
    expect(caption('plate', defaults)).toBe('The wobble is the tank’s modulation')
    expect(caption('moorer', defaults)).toBe('19 early taps × Early, then the combs’ tail')
    expect(caption('fdn', { ...defaults, damping: 6000 })).toBe('Highs at 6.0 kHz fade in 1.00 s')
    expect(caption('fdn', { ...defaults, damping: 20000 })).toBe('Damping off: every frequency fades alike')
    expect(caption('gerzon', defaults)).toBe('Fixed start, then the late tail · dial: Spread')
  })

  test('Gerzon names the floor when Decay is under it', () => {
    expect(caption('gerzon', { ...defaults, balance: 0, decayTime: 2 })).toBe('Below this Balance’s floor: the tail is 3.79 s')
    expect(caption('gerzon', { ...defaults, balance: 0, decayTime: 5 })).toBe('Fixed start, then the late tail · dial: Spread')
  })
})

describe('the spectral algorithm', () => {
  test('24 bars, fewer when Shift moves some past the top', () => {
    expect(count(plot('spectral', defaults).cells)).toBe(24)
    expect(count(plot('spectral', { ...defaults, shift: 12 }).cells)).toBeLessThan(14)
  })

  test('Warp keeps the ends in place, and Shift 12 doubles', () => {
    expect(warped(1, 0.7, 0)).toBeCloseTo(1, 9)
    expect(warped(0.1, 1, 0)).toBeGreaterThan(0.1)
    expect(warped(0.1, 0, 12)).toBeCloseTo(0.2, 9)
  })

  test('the tail is longer the less is refreshed, and never ends at 0', () => {
    expect(plot('spectral', { ...defaults, refresh: 0.5 }).end).toBeCloseTo(4096 / 48000 + 4, 9)
    expect(plot('spectral', { ...defaults, refresh: 0 }).end).toBe(Infinity)
  })
})

describe('the ambient algorithm', () => {
  const heights = (d: string) => [...d.matchAll(/-?[\d.]+ (-?[\d.]+)/g)].map((m) => Number(m[1]))

  test('the level swells to the top over Bloom, then falls over its own Decay', () => {
    const p = plot('ambient', { ...defaults, predelay: 100, bloom: 3 })
    const y = heights(p.line)
    expect(y[0]).toBeCloseTo(yOf(-60), 1)
    expect(y[120]).toBeCloseTo(yOf(0), 1)
    expect(y.at(-1)).toBeCloseTo(yOf(-60), 1)
    expect(p.end).toBeCloseTo(0.1 + 3 + 12, 9)
    expect(p.line).not.toContain('NaN')
  })

  test('at Bloom 0 it starts at the top', () => {
    const p = plot('ambient', { ...defaults, bloom: 0 })
    expect(p.line).not.toContain('NaN')
    expect(heights(p.line)[0]).toBeCloseTo(yOf(0), 1)
    expect(caption('ambient', { ...defaults, bloom: 0 })).toBe('Starts at once, then fades over 12.0 s')
  })

  test('the climbing part is dashed, under the whole, and gone at Shimmer 0', () => {
    const p = plot('ambient', defaults)
    expect(p.dashed).not.toBe('')
    expect(plot('ambient', { ...defaults, shimmer: 0 }).dashed).toBe('')
    expect(climbed(1, 1, 1)).toBeCloseTo(0.63, 1)
    expect(climbed(0.25, 1, 10)).toBeGreaterThan(climbed(0.25, 1, 1))
  })

  test('held, it stays at the top and never ends', () => {
    const p = plot('ambient', { ...defaults, hold: true })
    expect(p.end).toBe(Infinity)
    expect(heights(p.line).at(-1)).toBeCloseTo(yOf(0), 1)
    expect(p.dashed).toBe('')
  })
})

describe('Expanse', () => {
  test('at Warp 0 there is one echo every Delay, falling evenly, at every Density', () => {
    for (const density of [0, 0.5, 1]) {
      const v = { ...defaults, expanseWarp: 0, density, expanseDecay: 6 }
      const heard = expanseEchoes(v).flatMap((level, n) => (level > 1e-6 ? [{ n, db: 20 * Math.log10(level) }] : []))
      expect(heard.map(({ n }) => n)).toEqual([60, 120, 180, 240])
      heard.forEach(({ db }, k) => { expect(db).toBeCloseTo(-6 * (k + 1), 6) })
      expect(count(plot('expanse', v).stems)).toBe(4)
    }
  })

  test('Warp and Density multiply the echoes', () => {
    const stems = (density: number, expanseWarp: number) => count(plot('expanse', { ...defaults, density, expanseWarp }).stems)
    expect(stems(0, 1)).toBe(4)
    expect(stems(0.2, 0.6)).toBeGreaterThan(8)
    expect(stems(1, 0.6)).toBeGreaterThan(stems(0.2, 0.6))
    expect(plot('expanse', defaults).stems).not.toContain('NaN')
    expect(plot('expanse', { ...defaults, predelay: 100 }).end).toBeCloseTo(20.1, 9)
  })

  test('the caption reads its units together, or each on its own', () => {
    expect(caption('expanse', { ...defaults, density: 0 })).toBe('An echo every 600 ms, fading over 20.0 s')
    expect(caption('expanse', defaults)).toBe('Echoes at 296 to 600 ms, gone in 20.0 s')
    expect(caption('expanse', { ...defaults, expanseDelay: 1.5 })).toBe('Echoes at 740 ms to 1.50 s, gone in 20.0 s')
  })

  const heard = (v: typeof defaults) => expanseEchoes(v).flatMap((level, n) => (level > 1e-6 ? [n] : []))

  test('Twins draws pairs, 3/8 of a Delay apart', () => {
    const v = { ...defaults, style: 4, density: 0 }
    expect(heard(v)).toEqual([60, 83, 120, 143, 180, 203, 240])
    expect(caption('expanse', v)).toBe('Pairs 225 ms apart, every 600 ms')
  })

  test('Swell rises for a few Delays', () => {
    const v = { ...defaults, style: 3 }
    const echoes = expanseEchoes(v)
    const loud = (from: number, to: number) => Math.hypot(...echoes.slice(from, to))
    expect(loud(120, 180)).toBeGreaterThan(2 * loud(30, 90))
    expect(loud(180, 240)).toBeGreaterThan(loud(300, 360))
    expect(caption('expanse', v)).toBe('Loudest after 2.0 s, gone in 20.0 s')
  })

  test('Halo keeps its echoes and puts Density between them', () => {
    expect(heard({ ...defaults, style: 5, density: 0 })).toEqual([60, 120, 180, 240])
    const some = expanseEchoes({ ...defaults, style: 5, density: 0.3 }), more = expanseEchoes({ ...defaults, style: 5, density: 0.9 })
    expect(some[60]).toBeCloseTo(more[60] ?? 0, 9)
    expect(Math.hypot(...more.slice(61, 120))).toBeGreaterThan(1.5 * Math.hypot(...some.slice(61, 120)))
    expect(caption('expanse', { ...defaults, style: 5 })).toBe('An echo every 600 ms, each in a reverb')
  })

  test('a spare place draws Wide', () => {
    expect(plot('expanse', { ...defaults, style: 11 })).toEqual(plot('expanse', defaults))
  })
})

describe('the resonator', () => {
  test('a stem for each partial below 20 kHz, at whole multiples at Structure 0.28', () => {
    const found = partials(defaults)
    expect(count(plot('resonator', defaults).stems)).toBe(64)
    found.forEach(({ frequency }, i) => { expect(frequency / (found[0]?.frequency ?? 1)).toBeCloseTo(i + 1, 6) })
    expect(partials({ ...defaults, pitch: 96 })).toHaveLength(9)
  })

  test('Position takes partials away', () => {
    expect(partials({ ...defaults, position: 0.5 })[0]?.level).toBeCloseTo(0, 9)
  })

  test('notes read by name and cents', () => {
    expect([24, 48, 60, 69, 96, 61.5, 59.999].map(noteName)).toEqual(['C1', 'C3', 'C4', 'A4', 'C7', 'D4 −50', 'C4'])
  })
})
