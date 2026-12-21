// The panel's plain functions: the zoom to fit, and the Grains summary.

import { describe, expect, test } from 'vitest'
import { design, fitZoom, grainsSummary } from '../src/panel'

describe('fitZoom', () => {
  test('keeps the proportions: the tighter side decides', () => {
    expect(fitZoom(2080, 1080, design.width, design.height)).toBe(2)
    expect(fitZoom(520, 540, design.width, design.height)).toBe(0.5)
    expect(fitZoom(1040, 680, design.width, design.height + design.player)).toBe(1)
  })
})

describe('grainsSummary', () => {
  test('reads off at Amount 0, else Amount, Density and Duration', () => {
    expect(grainsSummary(0, 50, 40)).toBe('off')
    expect(grainsSummary(0.4, 50, 40)).toBe('40 % · 50 /s · 40 ms')
  })
})
