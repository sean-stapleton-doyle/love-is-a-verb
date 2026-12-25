// The panel's plain functions: the zoom to fit, and how times read.

import { describe, expect, test } from 'vitest'
import { design, fitZoom, milliseconds } from '../src/panel'

describe('fitZoom', () => {
  test('keeps the proportions: the tighter side decides', () => {
    expect(fitZoom(2080, 1704, design.width, design.height)).toBe(2)
    expect(fitZoom(520, 852, design.width, design.height)).toBe(0.5)
    expect(fitZoom(1040, 992, design.width, design.height + design.player)).toBe(1)
  })
})

describe('milliseconds', () => {
  test('tenths below 10 ms, whole milliseconds to 1 s, seconds from 1 s', () => {
    expect(milliseconds(5)).toBe('5.0 ms')
    expect(milliseconds(40)).toBe('40 ms')
    expect(milliseconds(999.4)).toBe('999 ms')
    expect(milliseconds(1000)).toBe('1.00 s')
    expect(milliseconds(6000)).toBe('6.00 s')
    expect(milliseconds(30000)).toBe('30.0 s')
  })
})
