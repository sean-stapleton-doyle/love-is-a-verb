import { expect, test } from 'vitest'
import { barLength } from '../src/meter'

test('bar length is linear in dB from -60 to 0', () => {
  expect(barLength(1)).toBe(1)
  expect(barLength(0.1)).toBeCloseTo(2 / 3, 9)
  expect(barLength(0.001)).toBeCloseTo(0, 9)
})

test('bar length stays within 0..1', () => {
  expect(barLength(0)).toBe(0)
  expect(barLength(1e-9)).toBe(0)
  expect(barLength(4)).toBe(1)
})
