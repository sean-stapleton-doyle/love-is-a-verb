// The example page, bound to the stand-in backend: initial values arrive,
// and each control sends what the plugin expects.

import './backend'
import { beforeAll, beforeEach, describe, expect, test } from 'vitest'
import { fire, sent, sentTo } from './backend'
import { loadPage, query, settle } from './page'

beforeAll(async () => {
  loadPage()
  await import('../src/main')
  await settle()
})

beforeEach(() => {
  sent.length = 0
})

describe('initial values', () => {
  test('the gain shows the relay value as text', () => {
    expect(query('output[data-param-value="gain"]').textContent).toBe('-6.0 dB')
  })

  test('the knob is turned to the gain', () => {
    const value = Number(query('.knob').style.getPropertyValue('--value'))
    expect(value).toBeCloseTo(54 / 72, 6)
  })

  test('the channels menu has the choices, with Mono chosen', () => {
    const select = query('select[data-param="channels"]') as HTMLSelectElement
    expect([...select.options].map((option) => option.text)).toEqual(['Stereo', 'Mono', 'Swap'])
    expect(select.value).toBe('1')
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

  test('choosing Swap sends its normalised index', () => {
    const select = query('select[data-param="channels"]') as HTMLSelectElement
    select.value = '2'
    select.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxchannels')).toContainEqual({ eventType: 'valueChanged', value: 1 })
  })

  test('Home on the knob sends the lowest gain as one gesture', () => {
    query('.knob').dispatchEvent(new KeyboardEvent('keydown', { key: 'Home', bubbles: true }))
    expect(sentTo('__juce__slidergain')).toEqual([
      { eventType: 'sliderDragStarted' },
      { eventType: 'valueChanged', value: -60 },
      { eventType: 'sliderDragEnded' },
    ])
  })

  test('double-clicking the knob resets the gain to its default', () => {
    query('.knob').dispatchEvent(new MouseEvent('dblclick', { bubbles: true }))
    expect(sentTo('__juce__slidergain')).toContainEqual({ eventType: 'valueChanged', value: 0 })
  })

  test('a value from the plugin updates the page', () => {
    fire('__juce__slidergain', { eventType: 'valueChanged', value: -60 })
    expect(query('output[data-param-value="gain"]').textContent).toBe('-inf dB')
  })
})

describe('the meter', () => {
  test('0 dB fills a bar and -60 dB empties it', () => {
    fire('meter', { left: 1, right: 0.001 })
    expect(query('#meter-left').style.getPropertyValue('--level')).toBe('1')
    expect(Number(query('#meter-right').style.getPropertyValue('--level'))).toBeCloseTo(0, 9)
  })
})
