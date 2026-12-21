// The example page, bound to the stand-in backend: initial values arrive,
// and each control sends what the plugin expects.

import './backend'
import { beforeAll, beforeEach, describe, expect, test } from 'vitest'
import { fire, parameters, sent, sentTo } from './backend'
import { loadPage, query, settle } from './page'

beforeAll(async () => {
  loadPage()
  await import('../src/main')
  await settle()
})

beforeEach(() => {
  sent.length = 0
})

describe('outside the Standalone app', () => {
  test('the test player panel stays hidden', () => {
    expect(query('.audition').hidden).toBe(true)
  })
})

describe('initial values', () => {
  test('decay shows the relay value as text', () => {
    expect(query('output[data-param-value="decay"]').textContent).toBe('0.70')
  })

  test('the decay knob is turned to the value', () => {
    const value = Number(query('.knob[data-param="decay"]').style.getPropertyValue('--value'))
    expect(value).toBeCloseTo(0.7 / 0.99, 6)
  })

  test('damping at the top of its range reads as off', () => {
    expect(query('output[data-param-value="damping"]').textContent).toBe('off')
  })

  test('mix reads as a percentage', () => {
    expect(query('output[data-param-value="mix"]').textContent).toBe('50 %')
  })

  test('every parameter has a control on the page', () => {
    for (const { id } of parameters) {
      expect(document.querySelector(`[data-param="${id}"]`), id).not.toBeNull()
    }
  })

  test('the envelope menu has the shapes, with Tukey chosen', () => {
    const select = query('select[data-param="grainEnvelope"]') as HTMLSelectElement
    expect([...select.options].map((option) => option.text)).toEqual(['Gaussian', 'Tukey', 'Expodec', 'Rexpodec'])
    expect(select.value).toBe('1')
  })

  test('the timing menu starts on Asynchronous', () => {
    expect((query('select[data-param="grainTiming"]') as HTMLSelectElement).value).toBe('1')
  })

  test('grain values read in their units', () => {
    expect(query('output[data-param-value="grainAmount"]').textContent).toBe('0 %')
    expect(query('output[data-param-value="grainPositionSpray"]').textContent).toBe('±20 ms')
    expect(query('output[data-param-value="grainPitch"]').textContent).toBe('0.00 st')
  })

  test('bypass starts off', () => {
    expect(query('button[data-param="bypass"]').getAttribute('aria-pressed')).toBe('false')
  })

  test('the "not connected" notice is hidden', () => {
    expect(document.body.classList.contains('no-backend')).toBe(false)
  })
})

describe('the page sends changes', () => {
  test('clicking bypass sends true', () => {
    query('button[data-param="bypass"]').click()
    expect(sentTo('__juce__togglebypass')).toContainEqual({ eventType: 'valueChanged', value: true })
  })

  test('Home on the decay knob sends the lowest decay as one gesture', () => {
    query('.knob[data-param="decay"]').dispatchEvent(new KeyboardEvent('keydown', { key: 'Home', bubbles: true }))
    expect(sentTo('__juce__sliderdecay')).toEqual([
      { eventType: 'sliderDragStarted' },
      { eventType: 'valueChanged', value: 0 },
      { eventType: 'sliderDragEnded' },
    ])
  })

  test('double-clicking the decay knob resets it to its default', () => {
    query('.knob[data-param="decay"]').dispatchEvent(new MouseEvent('dblclick', { bubbles: true }))
    expect(sentTo('__juce__sliderdecay')).toContainEqual({ eventType: 'valueChanged', value: 0.5 })
  })

  test('choosing Gaussian sends its normalised index', () => {
    const select = query('select[data-param="grainEnvelope"]') as HTMLSelectElement
    select.value = '0'
    select.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxgrainEnvelope')).toContainEqual({ eventType: 'valueChanged', value: 0 })
  })

  test('a pitch above 0 shows its sign', () => {
    fire('__juce__slidergrainPitch', { eventType: 'valueChanged', value: 7 })
    expect(query('output[data-param-value="grainPitch"]').textContent).toBe('+7.00 st')
  })

  test('a value from the plugin updates the page', () => {
    fire('__juce__sliderdamping', { eventType: 'valueChanged', value: 4500 })
    expect(query('output[data-param-value="damping"]').textContent).toBe('4.5 kHz')
  })
})

describe('the meter', () => {
  test('0 dB fills a bar and -60 dB empties it', () => {
    fire('meter', { left: 1, right: 0.001 })
    expect(query('#meter-left').style.getPropertyValue('--level')).toBe('1')
    expect(Number(query('#meter-right').style.getPropertyValue('--level'))).toBeCloseTo(0, 9)
  })
})
