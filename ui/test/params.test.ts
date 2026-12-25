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

  test('Shape names the four envelopes it passes, and reads in percent between them', () => {
    const at = (value: number) => {
      fire('__juce__slidergrainShape', { eventType: 'valueChanged', value })
      return query('output[data-param-value="grainShape"]').textContent
    }
    expect([0, 0.02, 0.1, 0.33, 0.42, 0.51, 0.7, 0.985, 1].map(at))
      .toEqual(['Square', 'Square', '10 %', 'Decay', '42 %', 'Bell', '70 %', 'Reverse', 'Reverse'])
    expect(at(0.5)).toBe('Bell')
  })

  test('the engine buttons change the cards; Feedback stays', () => {
    query('[data-param="grainEngine"] [data-choice="1"]').click()
    expect(sentTo('__juce__comboBoxgrainEngine')).toContainEqual({ eventType: 'valueChanged', value: 1 })
    fire('__juce__comboBoxgrainEngine', { eventType: 'valueChanged', value: 1 }) // the plugin's echo
    expect(shownGroups('#grains')).toEqual([
      ['Taps', ['Amount', 'Time', 'Taps', 'Sync']],
      ['Voice', ['Pitch', 'Filter']],
      ['Space', ['Width', 'Diffusion']],
      ['Feedback', ['Feedback', 'Tone']],
    ])
    expect(query('[data-param="grainEngine"] [data-choice="1"]').getAttribute('aria-pressed')).toBe('true')
    fire('__juce__comboBoxgrainEngine', { eventType: 'valueChanged', value: 0 })
    expect(shownGroups('#grains')).toHaveLength(5)
  })

  test('Density greys under a note length, and Time under a Sync', () => {
    const grey = (id: string) => query(`.knob[data-param="${id}"]`).closest('.control')?.classList.contains('idle')
    expect(grey('grainDensity')).toBe(false)
    fire('__juce__comboBoxgrainTiming', { eventType: 'valueChanged', value: 1 / 9 })
    expect(grey('grainDensity')).toBe(false)
    fire('__juce__comboBoxgrainTiming', { eventType: 'valueChanged', value: 5 / 9 })
    expect(grey('grainDensity')).toBe(true)
    fire('__juce__comboBoxgrainTiming', { eventType: 'valueChanged', value: 0 })
    expect(grey('grainDensity')).toBe(false)
    expect(grey('tapTime')).toBe(true) // 1/8D
    fire('__juce__comboBoxtapSync', { eventType: 'valueChanged', value: 0 })
    expect(grey('tapTime')).toBe(false)
    fire('__juce__comboBoxtapSync', { eventType: 'valueChanged', value: 5 / 8 })
  })

  test('the taps\' values and the two algorithms\' read in their units', () => {
    const at = (id: string, value: number) => {
      fire(`__juce__slider${id}`, { eventType: 'valueChanged', value })
      return query(`output[data-param-value="${id}"]`).textContent
    }
    expect(at('tapTime', 1500)).toBe('1.50 s')
    expect(at('tapCount', 3)).toBe('3')
    expect(at('tapFilter', -0.46)).toBe('LP 2.4 kHz')
    expect(at('tapFilter', 0.49)).toBe('HP 299 Hz')
    expect(at('tapFilter', 0)).toBe('off')
    expect(at('spectralWarp', -0.25)).toBe('−25 %')
    expect(at('spectralWarp', 0)).toBe('0 %')
    expect(at('spectralShift', 7)).toBe('+7.00 st')
    expect(at('spectralShift', 0)).toBe('0.00 st')
    expect(at('spectralRefresh', 0)).toBe('held')
    expect(at('spectralRefresh', 1)).toBe('100 %')
    expect(at('resonatorPitch', 48.2)).toBe('C3 +20')
    expect(at('resonatorPitch', 68.75)).toBe('A4 −25')
    expect(at('resonatorPitch', 48)).toBe('C3')
    expect(at('ambientDecay', 12)).toBe('12.0 s')
    expect(at('ambientBloom', 0)).toBe('at once')
    expect(at('ambientBloom', 0.8)).toBe('800 ms')
    expect(at('ambientBloom', 2)).toBe('2.00 s')
    expect(at('ambientTone', 20000)).toBe('open')
    expect(at('ambientTone', 5000)).toBe('5.0 kHz')
    expect(at('ambientLowCut', 20)).toBe('off')
    expect(at('ambientLowCut', 100)).toBe('100 Hz')
    expect(at('ambientRate', 0.167)).toBe('0.167 Hz')
    expect(at('expanseRate', 1.5)).toBe('1.50 Hz')
    expect(at('expanseDepth', 0.2)).toBe('20 %')
    expect(at('expanseDecay', 20)).toBe('20.0 s')
    expect(at('expanseDelay', 0.6)).toBe('600 ms')
    expect(at('expanseDelay', 1.5)).toBe('1.50 s')
    expect(at('expanseWarp', 0.6)).toBe('60 %')
    expect(at('expanseTone', 20000)).toBe('open')
    expect(at('expanseLowCut', 20)).toBe('off')
  })

  test('the Order buttons show Pre pressed, and each sends its index', () => {
    const pressed = () => [...document.querySelectorAll('[data-param="grainOrder"] button')].map((b) => b.getAttribute('aria-pressed'))
    expect(pressed()).toEqual(['true', 'false', 'false'])
    query('[data-param="grainOrder"] [data-choice="2"]').click()
    expect(sentTo('__juce__comboBoxgrainOrder')).toContainEqual({ eventType: 'valueChanged', value: 1 })
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 1 }) // the plugin's echo
    expect(pressed()).toEqual(['false', 'false', 'true'])
    expect(query('#flow').textContent).toBe('Both hear the input')
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 0 })
    expect(query('#flow').textContent).toBe('The reverb hears the grains')
  })

  test('the timing menu starts on Random and has the note lengths', () => {
    const select = query('select[data-param="grainTiming"]') as HTMLSelectElement
    expect(select.value).toBe('0')
    expect(select.options).toHaveLength(10)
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

  test('Tone sits in the Feedback card and Diffusion in the Shape card', () => {
    const card = (id: string) => query(`.knob[data-param="${id}"]`).closest('.group')
    expect(card('grainTone')).toBe(card('grainFeedback'))
    expect(card('grainDiffusion')).toBe(card('grainPanSpray'))
    expect(card('grainDiffusion')?.classList.contains('two')).toBe(true)
  })

  test('grain times from 1 s read in seconds', () => {
    fire('__juce__slidergrainPosition', { eventType: 'valueChanged', value: 1200 })
    expect(query('output[data-param-value="grainPosition"]').textContent).toBe('1.20 s')
    fire('__juce__slidergrainPosition', { eventType: 'valueChanged', value: 400 })
    expect(query('output[data-param-value="grainPosition"]').textContent).toBe('400 ms')
  })

  test('Buffer sits by Freeze, for the cloud only, and stretches what Position reads', () => {
    const buffer = query('.knob[data-param="grainBuffer"]')
    expect(buffer.closest('.band-head')).not.toBeNull()
    expect(query('output[data-param-value="grainBuffer"]').textContent).toBe('6.00 s')
    fire('__juce__slidergrainBuffer', { eventType: 'valueChanged', value: 30 })
    expect(query('output[data-param-value="grainBuffer"]').textContent).toBe('30.0 s')
    expect(query('output[data-param-value="grainPosition"]').textContent).toBe('2.00 s')
    expect(query('.knob[data-param="grainPosition"]').getAttribute('aria-valuetext')).toBe('2.00 s')
    fire('__juce__slidergrainBuffer', { eventType: 'valueChanged', value: 6 })
    expect(query('output[data-param-value="grainPosition"]').textContent).toBe('400 ms')

    fire('__juce__comboBoxgrainEngine', { eventType: 'valueChanged', value: 1 })
    expect(buffer.closest<HTMLElement>('.control')?.hidden).toBe(true)
    fire('__juce__comboBoxgrainEngine', { eventType: 'valueChanged', value: 0 })
    expect(buffer.closest<HTMLElement>('.control')?.hidden).toBe(false)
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

  test('choosing 1/8 sends its normalised index', () => {
    const select = query('select[data-param="grainTiming"]') as HTMLSelectElement
    select.value = '5'
    select.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxgrainTiming')).toContainEqual({ eventType: 'valueChanged', value: 5 / 9 })
    fire('__juce__comboBoxgrainTiming', { eventType: 'valueChanged', value: 0 })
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

// A combo box's value is normalised: index / (choices - 1), so Moorer is 1/8 and Expanse 1.
const showAlgorithm = (index: number) => { fire('__juce__comboBoxalgorithm', { eventType: 'valueChanged', value: index / 31 }) }

/** The shown groups, each with the names on its controls, in page order. */
function shownGroups(container: string): [string, string[]][] {
  return [...document.querySelectorAll(`${container} .group`)].filter(visible).map((group) => [
    group.querySelector('h3')?.textContent ?? '',
    [...group.querySelectorAll('.control .name')].map((name) => name.textContent),
  ])
}

describe('algorithms', () => {
  test('the Algorithm selector lists the algorithms and shows the plugin\'s', () => {
    const select = query('select[data-param="algorithm"]') as HTMLSelectElement
    expect([...select.options].map((o) => o.textContent)).toEqual(['Plate', 'Moorer', 'FDN', 'Gerzon', 'Tape echo', 'Expanse', 'Ambient', 'Spectral', 'Resonator'])
    expect(select.value).toBe('0')
  })

  test('a spare place from the host shows as the plate', () => {
    showAlgorithm(20)
    expect((query('#algorithm') as HTMLSelectElement).selectedOptions[0]?.text).toBe('Plate')
    expect(query('.stage').dataset.algorithm).toBe('plate')
    showAlgorithm(0)
  })

  test('the Style menu shows in Expanse alone, and names its line and its Density knob', () => {
    const style = query('#style') as HTMLSelectElement
    expect(visible(style)).toBe(false)
    showAlgorithm(5)
    expect(visible(style)).toBe(true)
    expect([...style.options].map((o) => o.text)).toEqual(['Wide', 'Gather', 'Cluster', 'Swell', 'Twins', 'Halo'])
    const pick = (index: number) => { fire('__juce__comboBoxexpanseStyle', { eventType: 'valueChanged', value: index / 15 }) }
    const lines = [0, 1, 2, 3, 4, 5].map((index) => {
      pick(index)
      expect(query('#style-density').textContent).toBe(index === 5 ? 'Reverb' : 'Density')
      return query('#style-blurb').textContent
    })
    expect(new Set(lines).size).toBe(6)
    pick(9)
    expect(style.selectedOptions[0]?.text).toBe('Wide')
    expect(query('#style-blurb').textContent).toBe(lines[0])
    pick(0)
    showAlgorithm(0)
  })

  test('choosing Moorer sends its normalised index', () => {
    const select = query('select[data-param="algorithm"]') as HTMLSelectElement
    select.value = '1'
    select.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxalgorithm')).toContainEqual({ eventType: 'valueChanged', value: 1 / 31 })
  })

  // docs/ui.md, "Each algorithm's groups".
  const groups: [string, [string, string[]][]][] = [
    ['Plate', [['Input', ['Bandwidth', 'Diffusion']], ['Tank', ['Damping', 'Size']], ['Motion', ['Rate', 'Depth']]]],
    ['Moorer', [['Reflections', ['Early']], ['Combs', ['Damping', 'Size']], ['Stereo', ['Width']]]],
    ['FDN', [['Reflections', ['Early']], ['Lines', ['Half decay', 'Size']], ['Motion', ['Rate', 'Depth']], ['Stereo', ['Width']]]],
    ['Gerzon', [['Short unit', ['Spread']], ['Outer loop', ['Balance']], ['Tail', ['Damping', 'Size']], ['Stereo', ['Width']]]],
    ['Tape echo', [['Heads', ['Heads', 'Intensity']], ['Tape', ['Wow', 'Tape drive']], ['Tone', ['Bass', 'Treble']],
      ['Levels', ['Input', 'Echo', 'Spring']]]],
    ['Expanse', [['Echo', ['Delay', 'Warp']], ['Spread', ['Density', 'Width']], ['Tail', ['Tone', 'Low cut']], ['Motion', ['Rate', 'Depth']]]],
    ['Ambient', [['Swell', ['Bloom', 'Size']], ['Shimmer', ['Amount', 'Interval']], ['Tail', ['Tone', 'Low cut', 'Width']], ['Motion', ['Rate', 'Depth']]]],
    ['Spectral', [['Spectrum', ['Warp', 'Shift']], ['Blur', ['Phase', 'Refresh']], ['Tail', ['Damping', 'Width']]]],
    ['Resonator', [['Tuning', ['Pitch', 'Structure']], ['Tone', ['Brightness', 'Position']], ['Stereo', ['Width']]]],
  ]

  test.each(groups.map(([name, expected], index) => [name, index, expected] as const))(
    '%s shows exactly its own groups, in order',
    (_name, index, expected) => {
      showAlgorithm(index)
      expect(shownGroups('.algorithm-groups')).toEqual(expected)
      showAlgorithm(0)
    },
  )

  test('the Decay knob is "Late tail" in Gerzon, "Smear" in Spectral and "Decay" in the others, on screen and to a screen reader', () => {
    const hero = () => [...document.querySelectorAll('.hero-name')].filter(visible).map((e) => e.textContent)
    for (const index of [0, 1, 2, 8]) {
      showAlgorithm(index)
      expect(hero()).toEqual(['Decay'])
      expect(query('.knob.big').getAttribute('aria-label')).toBe('Decay')
    }
    showAlgorithm(3)
    expect(hero()).toEqual(['Late tail'])
    expect(query('.knob.big').getAttribute('aria-label')).toBe('Late tail')
    showAlgorithm(7)
    expect(hero()).toEqual(['Smear'])
    expect(query('.knob.big').getAttribute('aria-label')).toBe('Smear')
    showAlgorithm(0)
  })

  test('the tape echo shows Repeat rate, as head 1\'s delay, in place of Decay', () => {
    showAlgorithm(4)
    const bigKnobs = [...document.querySelectorAll('.knob.big')].filter(visible)
    expect(bigKnobs.map((k) => k.getAttribute('aria-label'))).toEqual(['Repeat rate'])
    expect([...document.querySelectorAll('.hero-name')].filter(visible).map((e) => e.textContent)).toEqual(['Repeat rate'])
    // Repeat rate 0.5: head 1 at 69 x sqrt(0.40 / 0.156) ms.
    expect(query('output[data-param-value="repeatRate"]').textContent).toBe('110 ms')
    showAlgorithm(0)
    expect([...document.querySelectorAll('.knob.big')].filter(visible).map((k) => k.getAttribute('data-param'))).toEqual(['decayTime'])
  })

  test('the tape echo\'s graph has a stem per chosen head, and the caption says when the loop sustains itself', () => {
    showAlgorithm(4)
    fire('__juce__sliderintensity', { eventType: 'valueChanged', value: 0 })
    fire('__juce__comboBoxtapeHeads', { eventType: 'valueChanged', value: 6 / 6 })
    const stems = query('.plot [data-part="stems"]').getAttribute('d') ?? ''
    expect(stems.match(/M/g)).toHaveLength(3)
    expect(query('.caption').textContent).toBe('Heads 1+2+3 · one repeat each')

    fire('__juce__sliderintensity', { eventType: 'valueChanged', value: 0.8 })
    expect(query('.caption').textContent).toBe('Past the threshold: the loop sustains itself')

    fire('__juce__sliderintensity', { eventType: 'valueChanged', value: 0.3 })
    fire('__juce__comboBoxtapeHeads', { eventType: 'valueChanged', value: 0 })
    showAlgorithm(0)
  })

  test('the tape echo\'s levels read in percent and its gains in decibels', () => {
    expect(query('output[data-param-value="intensity"]').textContent).toBe('30 %')
    expect(query('output[data-param-value="bass"]').textContent).toBe('0.0 dB')
    fire('__juce__slidertreble', { eventType: 'valueChanged', value: -4 })
    expect(query('output[data-param-value="treble"]').textContent).toBe('−4.0 dB')
    fire('__juce__slidertreble', { eventType: 'valueChanged', value: 0 })
  })

  test('the FDN\'s Damping knob is named Half decay', () => {
    showAlgorithm(2)
    const shown = [...document.querySelectorAll('.knob[data-param="damping"]')].filter(visible)
    expect(shown.map((k) => k.getAttribute('aria-label'))).toEqual(['Half decay'])
    showAlgorithm(0)
  })

  test('the menu names the algorithm, one line describes it, and the stage\'s colours follow it', () => {
    for (const [index, algorithm, name] of [
      [1, 'moorer', 'Moorer'], [2, 'fdn', 'FDN'], [3, 'gerzon', 'Gerzon'], [4, 'tape-echo', 'Tape echo'],
      [5, 'expanse', 'Expanse'], [6, 'ambient', 'Ambient'],
      [7, 'spectral', 'Spectral'], [8, 'resonator', 'Resonator'], [0, 'plate', 'Plate'],
    ] as const) {
      showAlgorithm(index)
      expect(query('.stage').dataset.algorithm).toBe(algorithm)
      const menu = query('#algorithm') as HTMLSelectElement
      expect(menu.selectedOptions[0]?.text).toBe(name)
      expect([...document.querySelectorAll('.blurb')].filter(visible)).toHaveLength(1)
    }
  })

  test('every copy of a knob shows the same value, and each copy sends changes', () => {
    fire('__juce__sliderdamping', { eventType: 'valueChanged', value: 6000 })
    const outputs = [...document.querySelectorAll('output[data-param-value="damping"]')]
    expect(outputs).toHaveLength(5)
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

describe('the bands', () => {
  const bands = () => [...query('.panel').children].map((e) => e.id || e.className)

  test('the header holds Mix, the meter and Bypass', () => {
    for (const selector of ['[data-param="mix"]', '#meter-left', '#meter-right', '[data-param="bypass"]'])
      expect(query(selector).closest('.head'), selector).not.toBeNull()
  })

  test('the grain cards show beside the reverb\'s, in order', () => {
    expect(shownGroups('#grains')).toEqual([
      ['Cloud', ['Amount', 'Density', 'Duration', 'Timing']],
      ['Source', ['Position', 'Spray']],
      ['Pitch', ['Pitch', 'Spray']],
      ['Shape', ['Shape', 'Reverse', 'Width', 'Diffusion']],
      ['Feedback', ['Feedback', 'Tone']],
    ])
    expect(shownGroups('.algorithm-groups').map(([title]) => title)).toEqual(['Input', 'Tank', 'Motion'])
  })

  test('Post moves the reverb above the grains in the document, and keeps the focus', () => {
    expect(bands()).toEqual(['head', 'grains', 'order', 'reverb', 'motion'])
    const knob = query('.knob[data-param="grainAmount"]')
    knob.focus()
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 0.5 })
    expect(bands()).toEqual(['head', 'reverb', 'order', 'grains', 'motion'])
    expect(document.activeElement).toBe(knob)
    expect(query('#flow').textContent).toBe('The grains hear the reverb')
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 1 })
    expect(bands()).toEqual(['head', 'grains', 'order', 'reverb', 'motion'])
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 0 })
    expect(document.activeElement).toBe(knob)
  })

  test('the bands wait while a pointer is down, so a drag can end', () => {
    const knob = query('.knob[data-param="mix"]')
    knob.dispatchEvent(new Event('pointerdown', { bubbles: true }))
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 0.5 })
    expect(bands()).toEqual(['head', 'grains', 'order', 'reverb', 'motion'])
    knob.dispatchEvent(new Event('pointerup', { bubbles: true }))
    expect(bands()).toEqual(['head', 'reverb', 'order', 'grains', 'motion'])
    fire('__juce__comboBoxgrainOrder', { eventType: 'valueChanged', value: 0 })
  })

  test('the grains\' band is marked off until On', () => {
    expect(query('#grains').classList.contains('off')).toBe(true)
    expect(query('#grains-on').textContent).toBe('Off')
    fire('__juce__togglegrainOn', { eventType: 'valueChanged', value: true })
    expect(query('#grains').classList.contains('off')).toBe(false)
    expect(query('#grains-on').textContent).toBe('On')
    fire('__juce__togglegrainOn', { eventType: 'valueChanged', value: false })
  })
})

describe('the graph', () => {
  test('its caption follows the algorithm and the values', () => {
    fire('__juce__sliderdecayTime', { eventType: 'valueChanged', value: 3 })
    showAlgorithm(0)
    expect(query('.caption').textContent).toBe('The wobble is the tank’s modulation')
    showAlgorithm(2)
    fire('__juce__sliderdamping', { eventType: 'valueChanged', value: 6000 })
    expect(query('.caption').textContent).toBe('Highs at 6.0 kHz fade in 1.50 s')
    showAlgorithm(3)
    fire('__juce__sliderbalance', { eventType: 'valueChanged', value: 0.5 })
    fire('__juce__sliderdecayTime', { eventType: 'valueChanged', value: 0.5 })
    expect(query('.caption').textContent).toBe('Below this Balance’s floor: the tail is 0.92 s')
    fire('__juce__sliderbalance', { eventType: 'valueChanged', value: 1 })
    fire('__juce__sliderdecayTime', { eventType: 'valueChanged', value: 3 })
    showAlgorithm(0)
  })

  test('Spectral says when it is held, and the resonator counts its partials', () => {
    showAlgorithm(7)
    expect(query('.caption').textContent).toBe('Every bin fades on its own · 85 ms behind')
    fire('__juce__sliderspectralRefresh', { eventType: 'valueChanged', value: 0 })
    expect(query('.caption').textContent).toBe('Held: nothing new gets in')
    fire('__juce__sliderspectralRefresh', { eventType: 'valueChanged', value: 1 })
    showAlgorithm(8)
    expect(query('.caption').textContent).toBe('64 partials on C3')
    showAlgorithm(0)
  })

  test('Ambient has its own Decay, and Hold beside the menu, shown in no other algorithm', () => {
    const hold = query('button[data-param="ambientHold"]')
    expect(visible(hold)).toBe(false)
    fire('__juce__sliderambientBloom', { eventType: 'valueChanged', value: 0.8 })
    fire('__juce__sliderambientDecay', { eventType: 'valueChanged', value: 12 })
    showAlgorithm(6)
    expect(visible(hold)).toBe(true)
    expect([...document.querySelectorAll('.knob.big')].filter(visible).map((k) => k.getAttribute('data-param'))).toEqual(['ambientDecay'])
    expect(query('.caption').textContent).toBe('Swells for 0.80 s, then fades over 12.0 s')

    fire('__juce__toggleambientPlayOver', { eventType: 'valueChanged', value: false })
    sent.length = 0
    hold.click()
    expect(sentTo('__juce__toggleambientHold')).toContainEqual({ eventType: 'valueChanged', value: true })
    fire('__juce__toggleambientHold', { eventType: 'valueChanged', value: true })
    expect(hold.getAttribute('aria-pressed')).toBe('true')
    expect(query('.caption').textContent).toBe('Held: nothing new gets in')
    const over = query('button[data-param="ambientPlayOver"]')
    expect(visible(over)).toBe(true)
    fire('__juce__toggleambientPlayOver', { eventType: 'valueChanged', value: true })
    expect(query('.caption').textContent).toBe('Held: play over it')
    fire('__juce__toggleambientPlayOver', { eventType: 'valueChanged', value: false })
    fire('__juce__toggleambientHold', { eventType: 'valueChanged', value: false })
    showAlgorithm(0)
    expect(visible(over)).toBe(false)
  })

  test('Expanse has its own Decay and redraws when its controls move', () => {
    fire('__juce__sliderexpanseDecay', { eventType: 'valueChanged', value: 20 })
    fire('__juce__sliderexpanseDelay', { eventType: 'valueChanged', value: 0.6 })
    fire('__juce__sliderexpanseWarp', { eventType: 'valueChanged', value: 0 })
    showAlgorithm(5)
    expect([...document.querySelectorAll('.knob.big')].filter(visible).map((k) => k.getAttribute('data-param'))).toEqual(['expanseDecay'])
    expect(query('.caption').textContent).toBe('An echo every 600 ms, fading over 20.0 s')
    fire('__juce__sliderexpanseDensity', { eventType: 'valueChanged', value: 0.8 })
    fire('__juce__sliderexpanseWarp', { eventType: 'valueChanged', value: 0.6 })
    expect(query('.caption').textContent).toBe('Echoes at 296 to 600 ms, gone in 20.0 s')
    showAlgorithm(0)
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
