// Times given as note lengths (docs/buffer-and-sync.md, "Sync" and "The page").

import './backend'
import { beforeAll, beforeEach, describe, expect, test } from 'vitest'
import { fire, initialValues, parameters, sentTo, syncChoices } from './backend'
import { loadPage, query, settle } from './page'
import { lengthName, noteQuarters, timesDoubled, timeValue } from '../src/sync'

beforeAll(async () => {
  loadPage()
  await (await import('../src/main')).ready
  await settle()
})

function set(id: string, value: number | boolean): void {
  const info = parameters.find((p) => p.id === id)
  if (!info) throw new Error(`There is no ${id}`)
  const relay = { slider: 'slider', toggle: 'toggle', choice: 'comboBox' }[info.kind]
  fire(`__juce__${relay}${id}`, { eventType: 'valueChanged', value: info.kind === 'choice' ? Number(value) / info.max : value })
}
const sync = (id: string, choice: string) => { set(id, syncChoices.indexOf(choice)) }
const tempo = (bpm: number, bar = 4) => { fire('meter', { left: 0, right: 0, tempo: bpm, bar }) }
const reads = (id: string) => query(`output[data-param-value="${id}"]`).textContent
const control = (id: string) => query(`.knob[data-param="${id}"]`).closest('.control')

beforeEach(() => {
  for (const { id, kind, max } of parameters) {
    const value = initialValues[id] ?? 0
    set(id, kind === 'choice' ? Math.round(Number(value) * max) : value)
  }
  tempo(120)
})

describe('note lengths', () => {
  test('every choice has its length, and the spares none', () => {
    const quarters = syncChoices.map((_, i) => noteQuarters(i, 4))
    expect(quarters.map((q) => Number(q.toFixed(4)))).toEqual(
      [0, 0.125, 0.1667, 0.25, 0.375, 0.3333, 0.5, 0.75, 0.6667, 1, 1.5, 1.3333, 2, 3, 4, 8, 16, 32, 64, 128])
    expect(noteQuarters(14, 3.5)).toBe(3.5) // a bar of 7/8
    expect(noteQuarters(20, 4)).toBe(0)
  })

  test('a note that is too long is halved, one too short doubled, and one at an end stays', () => {
    expect(timesDoubled(0.5, [0, 0.5])).toBe(0)
    expect(timesDoubled(0.75, [0, 0.5])).toBe(-1)
    expect(timesDoubled(0.0625, [1, 60])).toBe(4)
  })

  test('their names, halved and doubled', () => {
    expect(lengthName(6)).toBe('1/8')
    expect(lengthName(7, -1)).toBe('1/16D')
    expect(lengthName(12, 1)).toBe('1/1')
    expect(lengthName(13, 2)).toBe('2/1D')
    expect(lengthName(16, -2)).toBe('1 bar')
    expect(lengthName(14, -1)).toBe('1/2 bar')
  })
})

describe('the Sync menus', () => {
  test('each time knob has one, named for it, with the notes and no spares; Free starts chosen', () => {
    const menus = [...document.querySelectorAll<HTMLSelectElement>('select.sync')]
    expect(menus.map((m) => m.getAttribute('aria-label')).sort()).toEqual([
      'Bloom sync', 'Buffer sync', 'Delay sync', 'Duration sync', 'LFO 1 sync', 'LFO 2 sync', 'Position snap', 'Predelay sync', 'Repeat rate sync'])
    for (const menu of menus) {
      expect([...menu.options].map((o) => o.text)).toEqual(syncChoices)
      expect(menu.value).toBe('0')
      expect(menu.closest('[role="slider"]'), 'a menu inside a slider can\'t be reached').toBeNull()
    }
  })

  test('picking a note sends it; the value then reads the note and the knob greys, not the value', () => {
    const menu = query('select[data-param="predelaySync"]') as HTMLSelectElement
    menu.value = '6'
    menu.dispatchEvent(new Event('change'))
    expect(sentTo('__juce__comboBoxpredelaySync').at(-1)).toEqual({ eventType: 'valueChanged', value: 6 / 31 })
    sync('predelaySync', '1/8')
    expect(reads('predelay')).toBe('1/8')
    expect(query('.knob[data-param="predelay"]').getAttribute('aria-valuetext')).toBe('1/8')
    expect(control('predelay')?.classList.contains('synced')).toBe(true)
    expect(control('predelay')?.classList.contains('idle')).toBe(false)
    sync('predelaySync', 'Free')
    expect(reads('predelay')).toBe('0 ms')
    expect(control('predelay')?.classList.contains('synced')).toBe(false)
  })

  test('a note that has to fit shows the one used, and follows the tempo', () => {
    sync('predelaySync', '1/4D') // 750 ms at 120; the longest Predelay is 500
    expect(reads('predelay')).toBe('1/4D → 1/8D')
    tempo(200)
    expect(reads('predelay')).toBe('1/4D')
    sync('grainBufferSync', '32 bars') // 38.4 s
    expect(reads('grainBuffer')).toBe('32 bars')
    tempo(120)
    expect(reads('grainBuffer')).toBe('32 → 16 bars')
  })

  test('Position keeps its knob, and reads the multiple it snaps to', () => {
    set('grainPosition', 800)
    sync('grainPositionSync', '1/8')
    expect(reads('grainPosition')).toBe('3 × 1/8')
    expect(control('grainPosition')?.classList.contains('synced')).toBe(false)
    expect(control('grainPosition')?.classList.contains('on-note'), 'its note mark is dark').toBe(true)
    set('grainPosition', 6000)
    expect(reads('grainPosition')).toBe('24 × 1/8')
    sync('grainPositionSync', '1 bar')
    expect(reads('grainPosition')).toBe('3 bars')
    sync('grainBufferSync', '8 bars')
    expect(reads('grainPosition')).toBe('8 bars')
    set('grainPosition', 0)
    expect(reads('grainPosition')).toBe('now')
  })

  test('the times come to what the plugin makes them', () => {
    sync('expanseDelaySync', '1/4T')
    expect(timeValue('expanseDelay')).toBeCloseTo(1 / 3, 9)
    sync('ambientBloomSync', '2 bars')
    tempo(140, 3.5) // two bars of 7/8 are 3 s
    expect(timeValue('ambientBloom')).toBeCloseTo(3, 9)
    tempo(120)
    set('tapeHeads', 6) // the last is head 3: 189 to 485 ms
    sync('tapeSync', '1/8')
    expect(reads('repeatRate')).toBe('1/8')
    expect(0.189 * (0.4 / 0.156) ** (1 - timeValue('repeatRate'))).toBeCloseTo(0.25, 9)
    set('tapeHeads', 0) // head 1: 69 to 177 ms
    expect(reads('repeatRate')).toBe('1/8 → 1/16')
    sync('lfo1Sync', '4 bars')
    expect(timeValue('lfo1Rate')).toBeCloseTo(1 / 8, 9)
  })
})

test('the graph is drawn with the synced time', () => {
  const line = () => query('.plot').querySelector('[data-part="line"]')?.getAttribute('d')
  const free = line()
  sync('predelaySync', '1/4')
  expect(line()).not.toBe(free)
  set('predelay', 500)
  const synced = line()
  sync('predelaySync', 'Free')
  expect(line()).toBe(synced)
})
