// The panel's plain functions: the zoom to fit, and the Grains summary.

import { describe, expect, test } from 'vitest'
import { design, fitZoom, grainsSummary, milliseconds } from '../src/panel'

describe('fitZoom', () => {
  test('keeps the proportions: the tighter side decides', () => {
    expect(fitZoom(2080, 1080, design.width, design.height)).toBe(2)
    expect(fitZoom(520, 540, design.width, design.height)).toBe(0.5)
    expect(fitZoom(1040, 680, design.width, design.height + design.player)).toBe(1)
  })
})

describe('grainsSummary', () => {
  test('reads off while the grains are off, else the order, Amount, Density and Duration', () => {
    expect(grainsSummary(false, 'Post', 0.5, 12, 300)).toBe('off')
    expect(grainsSummary(true, 'Post', 0.5, 12, 300)).toBe('Post · 50 % · 12 /s · 300 ms')
    expect(grainsSummary(true, 'Pre', 0, 12, 2000)).toBe('Pre · 0 % · 12 /s · 2.00 s')
  })
})

describe('milliseconds', () => {
  test('tenths below 10 ms, whole milliseconds to 1 s, seconds from 1 s', () => {
    expect(milliseconds(5)).toBe('5.0 ms')
    expect(milliseconds(40)).toBe('40 ms')
    expect(milliseconds(999.4)).toBe('999 ms')
    expect(milliseconds(1000)).toBe('1.00 s')
    expect(milliseconds(6000)).toBe('6.00 s')
  })
})
