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

  test('the envelope menu has the shapes, with Gaussian chosen', () => {
    const select = query('select[data-param="grainEnvelope"]') as HTMLSelectElement
    expect([...select.options].map((option) => option.text)).toEqual(['Gaussian', 'Tukey', 'Expodec', 'Rexpodec'])
    expect(select.value).toBe('0')
  })

  test('the Order menu has Pre, Post and Parallel, with Pre chosen', () => {
    const select = query('select[data-param="grainOrder"]') as HTMLSelectElement
    expect([...select.options].map((option) => option.text)).toEqual(['Pre', 'Post', 'Parallel'])
    expect(select.value).toBe('0')
  })

  test('the timing menu starts on Asynchronous', () => {
    expect((query('select[data-param="grainTiming"]') as HTMLSelectElement).value).toBe('1')
  })

  test('grain values read in their units', () => {
    expect(query('output[data-param-value="grainAmount"]').textContent).toBe('50 %')
    expect(query('output[data-param-value="grainDuration"]').textContent).toBe('300 ms')
    expect(query('output[data-param-value="grainPositionSpray"]').textContent).toBe('±300 ms')
    expect(query('output[data-param-value="grainPitch"]').textContent).toBe('0.00 st')
    expect(query('output[data-param-value="grainFeedback"]').textContent).toBe('30 %')
    expect(query('output[data-param-value="grainReverse"]').textContent).toBe('25 %')
    expect(query('output[data-param-value="grainTone"]').textContent).toBe('6.0 kHz')
    expect(query('output[data-param-value="grainDiffusion"]').textContent).toBe('50 %')
  })

  test('Tone sits in the Feedback card and Diffusion in the compact Shape card', () => {
    const card = (id: string) => query(`.knob[data-param="${id}"]`).closest('.group')
    expect(card('grainTone')).toBe(card('grainFeedback'))
    expect(card('grainDiffusion')).toBe(card('grainPanSpray'))
    expect(card('grainDiffusion')?.classList.contains('three')).toBe(true)
  })

  test('grain times from 1 s read in seconds', () => {
    fire('__juce__slidergrainPosition', { eventType: 'valueChanged', value: 1200 })
    expect(query('output[data-param-value="grainPosition"]').textContent).toBe('1.20 s')
    fire('__juce__slidergrainPosition', { eventType: 'valueChanged', value: 400 })
    expect(query('output[data-param-value="grainPosition"]').textContent).toBe('400 ms')
  })

  test('the grains\' On and Freeze start off, and send a press', () => {
    const on = query('button[data-param="grainOn"]')
    expect(on.getAttribute('aria-pressed')).toBe('false')
    expect(query('button[data-param="grainFreeze"]').getAttribute('aria-pressed')).toBe('false')
    on.click()
    expect(sentTo('__juce__togglegrainOn')).toContainEqual({ eventType: 'valueChanged', value: true })
    fire('__juce__togglegrainOn', { eventType: 'valueChanged', value: false })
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

  test('choosing Expodec sends its normalised index', () => {
    const select = query('select[data-param="grainEnvelope"]') as HTMLSelectElement
    select.value = '2'
    select.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxgrainEnvelope')).toContainEqual({ eventType: 'valueChanged', value: 2 / 3 })
    fire('__juce__comboBoxgrainEnvelope', { eventType: 'valueChanged', value: 0 })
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

// A control is shown when neither it nor anything holding it is hidden.
function visible(element: Element): boolean {
  for (let e: Element | null = element; e; e = e.parentElement) if (e.hasAttribute('hidden')) return false
  return true
}

// A combo box's value is normalised: index / (choices - 1), so Moorer is 1/4 and Tape echo 1.
const showMode = (index: number) => { fire('__juce__comboBoxmode', { eventType: 'valueChanged', value: index / 4 }) }

/** The shown groups, each with the names on its controls, in page order. */
function shownGroups(container: string): [string, string[]][] {
  return [...document.querySelectorAll(`${container} .group`)].filter(visible).map((group) => [
    group.querySelector('h2')?.textContent ?? '',
    [...group.querySelectorAll('.control .name')].map((name) => name.textContent),
  ])
}

describe('modes', () => {
  test('the Mode selector lists the modes and shows the plugin\'s', () => {
    const select = query('select[data-param="mode"]') as HTMLSelectElement
    expect([...select.options].map((o) => o.textContent)).toEqual(['Plate', 'Moorer', 'FDN', 'Gerzon', 'Tape echo'])
    expect(select.value).toBe('0')
  })

  test('choosing Moorer sends its normalised index', () => {
    const select = query('select[data-param="mode"]') as HTMLSelectElement
    select.value = '1'
    select.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxmode')).toContainEqual({ eventType: 'valueChanged', value: 1 / 4 })
  })

  // docs/ui.md, "Each mode's groups".
  const groups: [string, [string, string[]][]][] = [
    ['Plate', [['Input', ['Bandwidth', 'Diffusion']], ['Tank', ['Damping', 'Size']], ['Motion', ['Rate', 'Depth']]]],
    ['Moorer', [['Reflections', ['Early']], ['Combs', ['Damping', 'Size']], ['Stereo', ['Width']]]],
    ['FDN', [['Reflections', ['Early']], ['Lines', ['Half decay', 'Size']], ['Motion', ['Rate', 'Depth']], ['Stereo', ['Width']]]],
    ['Gerzon', [['Short unit', ['Spread']], ['Outer loop', ['Balance']], ['Tail', ['Damping', 'Size']], ['Stereo', ['Width']]]],
    ['Tape echo', [['Heads', ['Heads', 'Intensity']], ['Tape', ['Wow and flutter', 'Tape drive']], ['Tone', ['Bass', 'Treble']],
      ['Levels', ['Input', 'Echo', 'Spring']]]],
  ]

  test.each(groups.map(([name, expected], index) => [name, index, expected] as const))(
    '%s shows exactly its own groups, in order',
    (_name, index, expected) => {
      showMode(index)
      expect(shownGroups('.mode-groups')).toEqual(expected)
      showMode(0)
    },
  )

  test('the Decay knob is "Late tail" in Gerzon and "Decay" in the others, on screen and to a screen reader', () => {
    const hero = () => [...document.querySelectorAll('.hero-name')].filter(visible).map((e) => e.textContent)
    for (const index of [0, 1, 2]) {
      showMode(index)
      expect(hero()).toEqual(['Decay'])
      expect(query('.knob.big').getAttribute('aria-label')).toBe('Decay')
    }
    showMode(3)
    expect(hero()).toEqual(['Late tail'])
    expect(query('.knob.big').getAttribute('aria-label')).toBe('Late tail')
    showMode(0)
  })

  test('the tape echo shows Repeat rate, as head 1\'s delay, in place of Decay', () => {
    showMode(4)
    const bigKnobs = [...document.querySelectorAll('.knob.big')].filter(visible)
    expect(bigKnobs.map((k) => k.getAttribute('aria-label'))).toEqual(['Repeat rate'])
    expect([...document.querySelectorAll('.hero-name')].filter(visible).map((e) => e.textContent)).toEqual(['Repeat rate'])
    // Repeat rate 0.5: head 1 at sqrt(69 x 177) ms.
    expect(query('output[data-param-value="repeatRate"]').textContent).toBe('111 ms')
    showMode(0)
    expect([...document.querySelectorAll('.knob.big')].filter(visible).map((k) => k.getAttribute('data-param'))).toEqual(['decayTime'])
  })

  test('the tape echo\'s graph has a stem per chosen head, and the caption says when the loop sustains itself', () => {
    showMode(4)
    fire('__juce__sliderintensity', { eventType: 'valueChanged', value: 0 })
    fire('__juce__comboBoxtapeHeads', { eventType: 'valueChanged', value: 6 / 6 })
    const stems = query('.plot [data-part="stems"]').getAttribute('d') ?? ''
    expect(stems.match(/M/g)).toHaveLength(3)
    expect(query('.caption').textContent).toBe('Heads 1+2+3 · one repeat each')

    fire('__juce__sliderintensity', { eventType: 'valueChanged', value: 0.8 })
    expect(query('.caption').textContent).toBe('Past the threshold: the loop sustains itself')

    fire('__juce__sliderintensity', { eventType: 'valueChanged', value: 0.3 })
    fire('__juce__comboBoxtapeHeads', { eventType: 'valueChanged', value: 0 })
    showMode(0)
  })

  test('the tape echo\'s levels read in percent and its gains in decibels', () => {
    expect(query('output[data-param-value="intensity"]').textContent).toBe('30 %')
    expect(query('output[data-param-value="bass"]').textContent).toBe('0.0 dB')
    fire('__juce__slidertreble', { eventType: 'valueChanged', value: -4 })
    expect(query('output[data-param-value="treble"]').textContent).toBe('−4.0 dB')
    fire('__juce__slidertreble', { eventType: 'valueChanged', value: 0 })
  })

  test('the FDN\'s Damping knob is named Half decay', () => {
    showMode(2)
    const shown = [...document.querySelectorAll('.knob[data-param="damping"]')].filter(visible)
    expect(shown.map((k) => k.getAttribute('aria-label'))).toEqual(['Half decay'])
    showMode(0)
  })

  test('the header names the mode, and the stage\'s colours follow it', () => {
    for (const [index, mode, name] of [
      [1, 'moorer', 'Moorer'], [2, 'fdn', 'FDN'], [3, 'gerzon', 'Gerzon'], [4, 'tape-echo', 'Tape echo'], [0, 'plate', 'Plate'],
    ] as const) {
      showMode(index)
      expect(query('.stage').dataset.mode).toBe(mode)
      expect([...document.querySelectorAll('.mode-name')].filter(visible).map((e) => e.textContent)).toEqual([name])
    }
  })

  test('every copy of a knob shows the same value, and each copy sends changes', () => {
    fire('__juce__sliderdamping', { eventType: 'valueChanged', value: 6000 })
    const outputs = [...document.querySelectorAll('output[data-param-value="damping"]')]
    expect(outputs).toHaveLength(4)
    for (const output of outputs) expect(output.textContent).toBe('6.0 kHz')
    const knobs = [...document.querySelectorAll<HTMLElement>('.knob[data-param="damping"]')]
    const values = new Set(knobs.map((k) => k.style.getPropertyValue('--value')))
    expect(values.size).toBe(1)

    sent.length = 0
    knobs[3]?.dispatchEvent(new KeyboardEvent('keydown', { key: 'End', bubbles: true }))
    expect(sentTo('__juce__sliderdamping')).toContainEqual({ eventType: 'valueChanged', value: 20000 })
  })

  test('Spread reads in degrees and Balance as the share of wet signal', () => {
    expect(query('output[data-param-value="spread"]').textContent).toBe('23°')
    expect(query('output[data-param-value="balance"]').textContent).toBe('100 % wet')
    fire('__juce__sliderbalance', { eventType: 'valueChanged', value: 0 })
    expect(query('output[data-param-value="balance"]').textContent).toBe('36 % wet')
    fire('__juce__sliderbalance', { eventType: 'valueChanged', value: 1 })
  })

  test('Early and Width read as percentages', () => {
    expect(query('output[data-param-value="early"]').textContent).toBe('100 %')
    expect(query('output[data-param-value="width"]').textContent).toBe('100 %')
  })
})

describe('the Grains view', () => {
  const toggle = () => query('#grains-toggle')

  test('closed, the summary reads off and the mode\'s groups show', () => {
    expect(toggle().getAttribute('aria-expanded')).toBe('false')
    expect(toggle().textContent).toBe('Grains')
    expect(query('#grains-summary').textContent).toBe('off')
    expect(shownGroups('#grains')).toEqual([])
  })

  test('the button swaps the mode\'s groups for the grain groups, and back', () => {
    toggle().click()
    expect(toggle().getAttribute('aria-expanded')).toBe('true')
    expect(toggle().textContent).toBe('Back to Plate')
    expect(shownGroups('.mode-groups')).toEqual([])
    expect(shownGroups('#grains')).toEqual([
      ['Cloud', ['Amount', 'Density', 'Duration', 'Timing']],
      ['Source', ['Position', 'Spray', 'Freeze']],
      ['Pitch', ['Pitch', 'Spray', 'Reverse']],
      ['Shape', ['Envelope', 'Pan spray', 'Diffusion']],
      ['Feedback', ['Feedback', 'Tone']],
    ])
    toggle().click()
    expect(toggle().getAttribute('aria-expanded')).toBe('false')
    expect(shownGroups('.mode-groups').map(([title]) => title)).toEqual(['Input', 'Tank', 'Motion'])
  })

  test('changing Mode closes it', () => {
    toggle().click()
    showMode(3)
    expect(toggle().getAttribute('aria-expanded')).toBe('false')
    expect(shownGroups('#grains')).toEqual([])
    toggle().click()
    expect(toggle().textContent).toBe('Back to Gerzon')
    showMode(0)
  })

  test('the summary gives the order, Amount, Density and Duration while the grains are on', () => {
    fire('__juce__togglegrainOn', { eventType: 'valueChanged', value: true })
    expect(query('#grains-summary').textContent).toBe('Pre · 50 % · 12 /s · 300 ms')
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 0.5 })
    fire('__juce__slidergrainAmount', { eventType: 'valueChanged', value: 0.4 })
    fire('__juce__slidergrainDuration', { eventType: 'valueChanged', value: 1500 })
    expect(query('#grains-summary').textContent).toBe('Post · 40 % · 12 /s · 1.50 s')
    fire('__juce__togglegrainOn', { eventType: 'valueChanged', value: false })
    expect(query('#grains-summary').textContent).toBe('off')
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 0 })
    fire('__juce__slidergrainAmount', { eventType: 'valueChanged', value: 0.5 })
    fire('__juce__slidergrainDuration', { eventType: 'valueChanged', value: 300 })
  })
})

describe('the graph', () => {
  test('its caption follows the mode and the values', () => {
    fire('__juce__sliderdecayTime', { eventType: 'valueChanged', value: 3 })
    showMode(0)
    expect(query('.caption').textContent).toBe('The wobble is the tank’s modulation')
    showMode(2)
    fire('__juce__sliderdamping', { eventType: 'valueChanged', value: 6000 })
    expect(query('.caption').textContent).toBe('Highs at 6.0 kHz fade in 1.50 s')
    showMode(3)
    fire('__juce__sliderbalance', { eventType: 'valueChanged', value: 0.5 })
    fire('__juce__sliderdecayTime', { eventType: 'valueChanged', value: 0.5 })
    expect(query('.caption').textContent).toBe('Below this Balance’s floor: the tail is 0.92 s')
    fire('__juce__sliderbalance', { eventType: 'valueChanged', value: 1 })
    fire('__juce__sliderdecayTime', { eventType: 'valueChanged', value: 3 })
    showMode(0)
  })

  test('the plate draws its line and fill; the others\' parts stay empty', () => {
    const d = (part: string) => query(`.plot [data-part="${part}"]`).getAttribute('d') ?? ''
    expect(d('line')).toMatch(/^M/)
    expect(d('fill')).toMatch(/Z$/)
    expect(d('cells')).toBe('')
    expect(d('dial')).toBe('')
  })
})

describe('bypass', () => {
  test('shows aria-pressed from the plugin', () => {
    fire('__juce__togglebypass', { eventType: 'valueChanged', value: true })
    expect(query('button[data-param="bypass"]').getAttribute('aria-pressed')).toBe('true')
    fire('__juce__togglebypass', { eventType: 'valueChanged', value: false })
    expect(query('button[data-param="bypass"]').getAttribute('aria-pressed')).toBe('false')
  })
})

describe('the meter', () => {
  test('0 dB fills a bar and -60 dB empties it', () => {
    fire('meter', { left: 1, right: 0.001 })
    expect(query('#meter-left').style.getPropertyValue('--level')).toBe('1')
    expect(Number(query('#meter-right').style.getPropertyValue('--level'))).toBeCloseTo(0, 9)
  })
})
