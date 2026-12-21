// The example page, bound to the stand-in backend: initial values arrive,
// and each control sends what the plugin expects.

import './backend'
import { beforeAll, beforeEach, describe, expect, test } from 'vitest'
import { fire, parameters, sent, sentTo } from './backend'
import { loadPage, query, settle } from './page'

beforeAll(async () => {
  loadPage()
  await (await import('../src/main')).ready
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
  test('the decay time shows the relay value as text', () => {
    expect(query('output[data-param-value="decayTime"]').textContent).toBe('3.00 s')
  })

  test('the decay knob is turned to the value, on its skewed travel', () => {
    const value = Number(query('.knob[data-param="decayTime"]').style.getPropertyValue('--value'))
    const skew = Math.log(0.5) / Math.log((2 - 0.2) / (30 - 0.2))
    expect(value).toBeCloseTo(Math.pow((3 - 0.2) / (30 - 0.2), skew), 6)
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

  test('Home on the decay knob sends the shortest decay time as one gesture', () => {
    query('.knob[data-param="decayTime"]').dispatchEvent(new KeyboardEvent('keydown', { key: 'Home', bubbles: true }))
    expect(sentTo('__juce__sliderdecayTime')).toEqual([
      { eventType: 'sliderDragStarted' },
      { eventType: 'valueChanged', value: 0.2 },
      { eventType: 'sliderDragEnded' },
    ])
  })

  test('double-clicking the decay knob resets it to its default', () => {
    query('.knob[data-param="decayTime"]').dispatchEvent(new MouseEvent('dblclick', { bubbles: true }))
    expect(sentTo('__juce__sliderdecayTime')).toContainEqual({ eventType: 'valueChanged', value: 2 })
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

describe('modes', () => {
  const shown = (selector: string) => !query(selector).closest('[data-modes]')?.hasAttribute('hidden')
  const plateOnly = ['.knob[data-param="bandwidth"]', '.knob[data-param="inputDiffusion"]']
  const modulation = ['.knob[data-param="modulationDepth"]', '.knob[data-param="modulationRate"]']
  const early = ['.knob[data-param="early"]']
  const width = ['.knob[data-param="width"]']
  const space = [...early, ...width]
  const gerzon = ['.knob[data-param="spread"]', '.knob[data-param="balance"]']
  const plateShows = [...plateOnly, ...modulation]
  const moorerOnly = space
  // A control is shown when neither it nor its group is hidden.
  const visible = (selector: string) => {
    for (let e: Element | null = query(selector); e; e = e.parentElement)
      if (e.hasAttribute('hidden')) return false
    return true
  }
  const everyMode = ['.knob[data-param="decayTime"]', '.knob[data-param="damping"]', '.knob[data-param="size"]', '.knob[data-param="mix"]', '.knob[data-param="grainAmount"]']

  test('the Mode selector lists the modes and shows the plugin\'s', () => {
    const select = query('select[data-param="mode"]') as HTMLSelectElement
    expect([...select.options].map((o) => o.textContent)).toEqual(['Plate', 'Moorer', 'FDN', 'Gerzon'])
    expect(select.value).toBe('0')
  })

  test('the plate shows its own controls and hides the Moorer\'s', () => {
    for (const s of [...plateShows, ...everyMode]) expect(shown(s), s).toBe(true)
    for (const s of moorerOnly) expect(shown(s), s).toBe(false)
  })

  // A combo box's value is normalised: index / (choices - 1), so Moorer is 1/3, FDN 2/3 and Gerzon 1.
  test('choosing Moorer sends its normalised index', () => {
    const select = query('select[data-param="mode"]') as HTMLSelectElement
    select.value = '1'
    select.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxmode')).toContainEqual({ eventType: 'valueChanged', value: 1 / 3 })
  })

  test('Moorer from the plugin hides the plate\'s controls and shows Early and Width; Plate brings them back', () => {
    fire('__juce__comboBoxmode', { eventType: 'valueChanged', value: 1 / 3 })
    for (const s of [...moorerOnly, ...everyMode]) expect(shown(s), s).toBe(true)
    for (const s of plateShows) expect(shown(s), s).toBe(false)

    fire('__juce__comboBoxmode', { eventType: 'valueChanged', value: 0 })
    for (const s of [...plateShows, ...everyMode]) expect(shown(s), s).toBe(true)
    for (const s of moorerOnly) expect(shown(s), s).toBe(false)
  })

  test('FDN shows Modulation and Space, and hides Bandwidth and Diffusion', () => {
    fire('__juce__comboBoxmode', { eventType: 'valueChanged', value: 2 / 3 })
    for (const s of [...modulation, ...space, ...everyMode]) expect(visible(s), s).toBe(true)
    for (const s of [...plateOnly, ...gerzon]) expect(visible(s), s).toBe(false)
    fire('__juce__comboBoxmode', { eventType: 'valueChanged', value: 0 })
  })

  test('Gerzon shows Spread, Balance and Width, and hides Early, Modulation, Bandwidth and Diffusion', () => {
    fire('__juce__comboBoxmode', { eventType: 'valueChanged', value: 1 })
    for (const s of [...gerzon, ...width, ...everyMode]) expect(visible(s), s).toBe(true)
    for (const s of [...early, ...modulation, ...plateOnly]) expect(visible(s), s).toBe(false)
    fire('__juce__comboBoxmode', { eventType: 'valueChanged', value: 0 })
    for (const s of gerzon) expect(visible(s), s).toBe(false)
  })

  test('Spread reads in degrees and Balance as the share of reverb', () => {
    expect(query('output[data-param-value="spread"]').textContent).toBe('23°')
    expect(query('output[data-param-value="balance"]').textContent).toBe('100 % reverb')
    fire('__juce__sliderbalance', { eventType: 'valueChanged', value: 0 })
    expect(query('output[data-param-value="balance"]').textContent).toBe('36 % reverb')
  })

  test('the group that holds Early and Width is called Space', () => {
    expect(query('.knob[data-param="early"]').closest('fieldset')?.querySelector('legend')?.textContent).toBe('Space')
  })

  test('Early and Width read as percentages', () => {
    expect(query('output[data-param-value="early"]').textContent).toBe('100 %')
    expect(query('output[data-param-value="width"]').textContent).toBe('100 %')
  })
})

describe('the meter', () => {
  test('0 dB fills a bar and -60 dB empties it', () => {
    fire('meter', { left: 1, right: 0.001 })
    expect(query('#meter-left').style.getPropertyValue('--level')).toBe('1')
    expect(Number(query('#meter-right').style.getPropertyValue('--level'))).toBeCloseTo(0, 9)
  })
})
