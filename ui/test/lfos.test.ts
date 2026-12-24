// The LFOs' strip, the marks on the knobs, and the greying of what does
// nothing (docs/lfos.md, "The page"; docs/ui.md, "Greyed controls").

import './backend'
import { beforeAll, beforeEach, describe, expect, test } from 'vitest'
import { fire, initialValues, parameters, sentTo } from './backend'
import { loadPage, query, settle } from './page'
import { movedParameter, wavePath, whyStill, type Situation } from '../src/lfos'

beforeAll(async () => {
  loadPage()
  await (await import('../src/main')).ready
  await settle()
})

/** Sets a parameter as the plugin would: a slider's own value, a switch, or a choice's index. */
function set(id: string, value: number | boolean): void {
  const info = parameters.find((p) => p.id === id)
  if (!info) throw new Error(`There is no ${id}`)
  const relay = { slider: 'slider', toggle: 'toggle', choice: 'comboBox' }[info.kind]
  fire(`__juce__${relay}${id}`, { eventType: 'valueChanged', value: info.kind === 'choice' ? Number(value) / info.max : value })
}

const algorithms = ['plate', 'moorer', 'fdn', 'gerzon', 'tape-echo', 'expanse', 'ambient', 'spectral', 'resonator']
const targets = ['off', 'mix', 'tone', 'lowCut', 'width', 'echoDensity', 'shimmer', 'grainPosition', 'grainDensity', 'grainPitch'] as const

function setAlgorithm(name: string): void {
  set('algorithm', algorithms.indexOf(name))
}
function point(n: 1 | 2, target: (typeof targets)[number]): void {
  set(`lfo${String(n)}Target`, targets.indexOf(target))
}
function send(first: number, second = 0): void {
  const view = (value: number) => ({ value, phase: 0.25, from: 0, to: value })
  fire('meter', { left: 0, right: 0, lfos: [view(first), view(second)] })
}
const isIdle = (id: string) => {
  const control = query(`[data-param="${id}"]`)
  return (control.closest('.control') ?? control).classList.contains('idle')
}

beforeEach(() => {
  for (const { id, kind, max } of parameters) {
    const value = initialValues[id] ?? 0
    set(id, kind === 'choice' ? Math.round(Number(value) * max) : value)
  }
  send(0)
})

describe('the LFOs\' strip', () => {
  test('both start pointed at nothing, and their menus send a choice', () => {
    for (const id of ['#lfo1', '#lfo2']) expect(query(id).classList.contains('still'), id).toBe(true)
    const menu = query('select[data-param="lfo1Target"]') as HTMLSelectElement
    expect([...menu.options].map((o) => o.text)).toEqual(['Off', 'Mix', 'Tone', 'Low cut', 'Width', 'Echo density', 'Shimmer', 'Grain position', 'Grain density', 'Grain pitch'])
    menu.value = '2'
    menu.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxlfo1Target').at(-1)?.eventType).toBe('valueChanged')
  })

  test('Rate reads as the length of a cycle up to 1 Hz, and Amount with its sign', () => {
    const read = (id: string, value: number) => {
      set(id, value)
      return query(`output[data-param-value="${id}"]`).textContent
    }
    expect([0.01, 0.03, 0.1, 0.4, 1, 2].map((v) => read('lfo1Rate', v))).toEqual(['100 s', '33 s', '10 s', '2.5 s', '1.00 Hz', '2.00 Hz'])
    expect([0.25, 0, -1].map((v) => read('lfo1Amount', v))).toEqual(['+25 %', '0 %', '−100 %'])
  })

  test('the dot sits on the curve, whatever the shape', () => {
    const height = (path: string, x: number) => {
      const points = path.slice(1).split(' L').map((p) => p.split(' ').map(Number)).map(([px = 0, py = 0]) => ({ x: px, y: py }))
      const next = Math.max(1, points.findIndex((p) => p.x >= x))
      const a = points[next - 1] ?? { x: 0, y: 0 }
      const b = points[next] ?? a
      return a.y + ((b.y - a.y) * (x - a.x)) / (b.x - a.x)
    }
    const cases: [number, number][] = [[0, 1], [1, 1], [2, 0.8 * (0.5 - 0.5 * Math.cos(Math.PI / 4))]]
    for (const [shape, value] of cases) {
      set('lfo1Shape', shape)
      fire('meter', { left: 0, right: 0, lfos: [{ value, phase: 0.25, from: 0, to: 0.8 }, { value: 0, phase: 0, from: 0, to: 0 }] })
      const dot = query('#lfo1 [data-part="dot"]')
      const path = query('#lfo1 [data-part="wave"]').getAttribute('d') ?? ''
      expect(Math.abs(height(path, Number(dot.getAttribute('cx'))) - Number(dot.getAttribute('cy'))), String(shape)).toBeLessThan(0.3)
    }
    expect(wavePath(1).split('L')).toHaveLength(4)
  })
})

describe('the marks', () => {
  test('one moves on the target\'s knob, which itself stays; two LFOs add up and stop at the end', () => {
    setAlgorithm('expanse')
    set('expanseDensity', 0.5)
    set('lfo1Amount', 0.5)
    set('lfo2Amount', 1)
    point(1, 'echoDensity')
    send(1)
    const knob = query('.knob[data-param="expanseDensity"]')
    expect(knob.classList.contains('moved')).toBe(true)
    expect(Number(knob.style.getPropertyValue('--moved'))).toBeCloseTo(0.75, 3)
    expect(Number(knob.style.getPropertyValue('--value'))).toBeCloseTo(0.5, 6)
    point(2, 'echoDensity')
    send(1, 1)
    expect(Number(knob.style.getPropertyValue('--moved'))).toBe(1)
    send(1, -1)
    expect(Number(knob.style.getPropertyValue('--moved'))).toBeCloseTo(0.25, 3)
  })

  test('they go with the target, the algorithm and Bypass', () => {
    const marked = () => [...document.querySelectorAll('.knob.moved')].map((k) => k.getAttribute('data-param'))
    setAlgorithm('expanse')
    point(1, 'echoDensity')
    send(1)
    expect(marked()).toEqual(['expanseDensity'])
    point(1, 'mix')
    send(1)
    expect(marked()).toEqual(['mix'])
    set('bypass', true)
    send(1)
    expect(marked()).toEqual([])
    set('bypass', false)
    point(1, 'echoDensity')
    setAlgorithm('plate')
    send(1)
    expect(marked()).toEqual([])
  })

  test('every target names a knob that the algorithm shows', () => {
    for (const algorithm of algorithms)
      for (const target of targets) {
        const id = movedParameter(target, { algorithm, taps: false })
        if (id === undefined) continue
        setAlgorithm(algorithm)
        const shown = [...document.querySelectorAll<HTMLElement>(`.knob[data-param="${id}"]`)].filter((k) => k.closest('[hidden]') === null)
        expect(shown.length, `${algorithm}, ${target}`).toBeGreaterThan(0)
      }
  })
})

describe('why an LFO moves nothing', () => {
  const now: Situation = { algorithm: 'ambient', taps: false, grainsOn: true, timed: false, held: false }
  test('says the reason', () => {
    expect(whyStill('shimmer', now)).toBe('')
    expect(whyStill('off', now)).toBe('')
    expect(whyStill('echoDensity', now)).toBe('Not in this reverb')
    expect(whyStill('grainDensity', { ...now, taps: true })).toBe('Not in Taps')
    expect(whyStill('grainPitch', { ...now, taps: true })).toBe('')
    expect(whyStill('grainPitch', { ...now, grainsOn: false })).toBe('Grains are off')
    expect(whyStill('grainDensity', { ...now, timed: true })).toBe('Set by Timing')
    expect(whyStill('tone', { ...now, held: true })).toBe('Held')
    expect(whyStill('width', { ...now, held: true })).toBe('')
  })

  test('and the strip shows it in the curve\'s place', () => {
    setAlgorithm('plate')
    point(1, 'shimmer')
    expect(query('#lfo1 .lfo-note').textContent).toBe('Not in this reverb')
    expect(query('#lfo1 .swing').hasAttribute('hidden')).toBe(true)
    setAlgorithm('ambient')
    expect(query('#lfo1 .lfo-note').hidden).toBe(true)
    expect(query('#lfo1 .swing').hasAttribute('hidden')).toBe(false)
    expect(query('#lfo1').classList.contains('still')).toBe(false)
  })
})

describe('greyed controls', () => {
  test('a speed with no depth', () => {
    for (const [depth, rate] of [['modulationDepth', 'modulationRate'], ['ambientDepth', 'ambientRate'], ['expanseDepth', 'expanseRate']] as const) {
      expect(isIdle(rate), rate).toBe(false)
      set(depth, 0)
      expect(isIdle(rate), rate).toBe(true)
    }
  })

  test('Interval without Shimmer, unless an LFO opens it', () => {
    setAlgorithm('ambient')
    expect(isIdle('ambientInterval')).toBe(false)
    set('ambientShimmer', 0)
    expect(isIdle('ambientInterval')).toBe(true)
    point(2, 'shimmer')
    expect(isIdle('ambientInterval')).toBe(false)
  })

  test('what Hold shuts out, until Play over', () => {
    setAlgorithm('ambient')
    set('ambientPlayOver', false)
    expect(isIdle('ambientPlayOver')).toBe(true)
    set('ambientHold', true)
    expect(isIdle('ambientPlayOver')).toBe(false)
    const shut = ['ambientDecay', 'ambientBloom', 'ambientShimmer', 'ambientInterval', 'ambientTone', 'ambientLowCut', 'predelay']
    for (const id of shut) expect(isIdle(id), id).toBe(true)
    for (const id of ['size', 'ambientRate', 'ambientDepth', 'width', 'mix']) expect(isIdle(id), id).toBe(false)
    set('ambientPlayOver', true)
    for (const id of shut) expect(isIdle(id), id).toBe(false)
    set('ambientPlayOver', false)
    setAlgorithm('expanse')
    expect(isIdle('predelay')).toBe(false)
  })

  test('Order while the grains are off, but not Freeze', () => {
    expect(isIdle('grainOrder')).toBe(true)
    expect(isIdle('grainFreeze')).toBe(false)
    set('grainOn', true)
    expect(isIdle('grainOrder')).toBe(false)
  })

  test('an LFO with no target or no Amount; its Target menu never', () => {
    expect(['Rate', 'Shape', 'Amount', 'Target'].map((k) => isIdle(`lfo1${k}`))).toEqual([true, true, true, false])
    point(1, 'mix')
    expect(['Rate', 'Shape', 'Amount', 'Target'].map((k) => isIdle(`lfo1${k}`))).toEqual([false, false, false, false])
    set('lfo1Amount', 0)
    expect(['Rate', 'Shape', 'Amount', 'Target'].map((k) => isIdle(`lfo1${k}`))).toEqual([true, true, false, false])
  })

  test('everything, bypassed', () => {
    set('bypass', true)
    expect(query('.stage').classList.contains('bypassed')).toBe(true)
    set('bypass', false)
    expect(query('.stage').classList.contains('bypassed')).toBe(false)
  })
})
