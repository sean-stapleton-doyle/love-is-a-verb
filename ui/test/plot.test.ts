// The graph under Decay, as plain functions of the values (docs/ui.md,
// "The graph and caption").

import { describe, expect, test } from 'vitest'
import { caption, gerzonFloor, plot, yOf, type PlotValues } from '../src/plot'

const defaults: PlotValues = {
  predelay: 0, decayTime: 2, damping: 18000, dampingMax: 20000, modulationDepth: 0.5, modulationRate: 1,
  early: 1, size: 1, spread: 0.5, balance: 1,
}

/** The last point of a path, as numbers. */
function lastPoint(d: string): [number, number] {
  const numbers = d.match(/-?\d+(\.\d+)?/g)?.map(Number) ?? []
  return [numbers[numbers.length - 2] ?? NaN, numbers[numbers.length - 1] ?? NaN]
}

const count = (d: string) => (d.match(/M/g) ?? []).length

describe('plot', () => {
  test.each(['plate', 'moorer', 'fdn'])('the %s line reaches -60 dB at Predelay + Decay', (mode) => {
    const v = { ...defaults, predelay: 120, decayTime: 3 }
    const p = plot(mode, v)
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

  test('the plate fills under its line and draws no other mode\'s parts', () => {
    const p = plot('plate', defaults)
    expect(p.fill).toMatch(/Z$/)
    expect([p.cells, p.stems, p.dashed, p.dial]).toEqual(['', '', '', ''])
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
  test('each mode\'s line', () => {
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
