// The test player panel in the Standalone app, bound to the stand-in backend:
// it shows the plugin's status, and each control calls its native function.

import './backend'
import { beforeAll, beforeEach, describe, expect, test } from 'vitest'
import { calls, callsTo, fire, nativeFunctions } from './backend'
import { loadPage, query, settle } from './page'
import { statusText, type AuditionStatus } from '../src/audition'

const signals = [
  { id: 'click', name: 'Click' },
  { id: 'noiseBurst', name: 'Noise burst' },
  { id: 'drums', name: 'Drums' },
  { id: 'pluck', name: 'Pluck' },
  { id: 'electricPiano', name: 'Electric piano' },
]

const idle: AuditionStatus = {
  sources: signals, selected: 'click', source: 'Click', playing: false, position: 0, length: 0,
  loading: false, rendering: false, progress: 0, lastRender: '', error: '', note: '',
}

const ok = () => ({ ok: true })

beforeAll(async () => {
  Object.assign(nativeFunctions, {
    getHostInfo: () => ({ standalone: true }),
    auditionSources: () => ({ ok: true, ...idle, repeat: true, gap: 2, level: 0, tempo: 100 }),
    auditionSelect: (id: unknown) => (id === 'nope' ? { ok: false, error: 'No source called nope' } : { ok: true }),
    auditionOpenFile: ok,
    auditionPlay: ok,
    auditionStop: ok,
    auditionSet: ok,
    auditionRender: ok,
    auditionReveal: ok,
  })
  loadPage()
  await (await import('../src/main')).ready
  await settle()
})

beforeEach(() => {
  calls.length = 0
})

const source = () => query('#audition-source') as HTMLSelectElement
const status = () => query('#audition-status')

function input(selector: string, value: string): void {
  const element = query(selector) as HTMLInputElement
  element.value = value
  element.dispatchEvent(new Event('input'))
}

describe('in the Standalone app', () => {
  test('the panel shows, with the sources and the saved settings', () => {
    expect(query('.audition').hidden).toBe(false)
    expect([...source().options].map((o) => o.text)).toEqual(['Click', 'Noise burst', 'Drums', 'Pluck', 'Electric piano'])
    expect(source().value).toBe('click')
    expect((query('#audition-repeat') as HTMLInputElement).checked).toBe(true)
    expect(query('#audition-gap-value').textContent).toBe('2.0 s')
    expect(query('#audition-level-value').textContent).toBe('0.0 dB')
    expect(query('#audition-play').textContent).toBe('Play')
  })

  test('picking a source calls auditionSelect', async () => {
    source().value = 'drums'
    source().dispatchEvent(new Event('change'))
    await settle()
    expect(callsTo('auditionSelect')).toEqual([['drums']])
  })

  test('a refused call shows its error', async () => {
    const nope = document.createElement('option')
    nope.value = 'nope'
    nope.textContent = 'Nope'
    source().append(nope)
    source().value = 'nope'
    source().dispatchEvent(new Event('change'))
    await settle()
    expect(status().textContent).toBe('No source called nope')
    expect(status().classList.contains('error')).toBe(true)
  })

  test('Open file calls auditionOpenFile', async () => {
    query('#audition-open').click()
    await settle()
    expect(callsTo('auditionOpenFile')).toHaveLength(1)
  })

  test('Play plays, and once playing the button stops', async () => {
    query('#audition-play').click()
    await settle()
    expect(callsTo('auditionPlay')).toHaveLength(1)

    fire('audition', { ...idle, selected: 'drums', source: 'Drums', playing: true, position: 0.84, length: 2.4 })
    expect(query('#audition-play').textContent).toBe('Stop')
    expect(query('#audition-play').getAttribute('aria-pressed')).toBe('true')
    expect(status().textContent).toBe('0.8 / 2.4 s')
    expect(status().classList.contains('error')).toBe(false)
    expect(source().value).toBe('drums')

    query('#audition-play').click()
    await settle()
    expect(callsTo('auditionStop')).toHaveLength(1)
  })

  test('Repeat, Gap and Level call auditionSet with just what changed', async () => {
    const repeat = query('#audition-repeat') as HTMLInputElement
    repeat.checked = false
    repeat.dispatchEvent(new Event('change'))
    input('#audition-gap', '3.5')
    input('#audition-level', '-6')
    await settle()
    expect(callsTo('auditionSet')).toEqual([[{ repeat: false }], [{ gap: 3.5 }], [{ level: -6 }]])
    expect(query('#audition-gap-value').textContent).toBe('3.5 s')
    expect(query('#audition-level-value').textContent).toBe('-6.0 dB')
  })

  test('Tempo is sent once typed, held to 40 to 240', async () => {
    const tempo = query('#audition-tempo') as HTMLInputElement
    expect(tempo.value).toBe('100')
    const typed: [string, string][] = [['128', '128'], ['5', '40'], ['999', '240'], ['', '100']]
    for (const [text, shown] of typed) {
      tempo.value = text
      tempo.dispatchEvent(new Event('change'))
      expect(tempo.value).toBe(shown)
    }
    await settle()
    expect(callsTo('auditionSet')).toEqual([[{ tempo: 128 }], [{ tempo: 40 }], [{ tempo: 240 }], [{ tempo: 100 }]])
  })

  test('Render shows progress, then the file, which Show in Finder reveals', async () => {
    query('#audition-render').click()
    await settle()
    expect(callsTo('auditionRender')).toHaveLength(1)

    fire('audition', { ...idle, rendering: true, progress: 0.42 })
    expect(status().textContent).toBe('Rendering 42 %')
    expect((query('#audition-render') as HTMLButtonElement).disabled).toBe(true)
    expect(query('#audition-reveal').hidden).toBe(true)

    fire('audition', { ...idle, lastRender: 'Click-2026-12-21-104455.wav' })
    expect(status().textContent).toBe('Saved Click-2026-12-21-104455.wav')
    expect((query('#audition-render') as HTMLButtonElement).disabled).toBe(false)
    expect(query('#audition-reveal').hidden).toBe(false)

    query('#audition-reveal').click()
    await settle()
    expect(callsTo('auditionReveal')).toHaveLength(1)
  })

  test('a loaded file joins the list and is selected', () => {
    fire('audition', {
      ...idle, sources: [...signals, { id: 'file', name: 'vocals.wav' }], selected: 'file', source: 'vocals.wav',
    })
    expect([...source().options].map((o) => o.text)).toContain('vocals.wav')
    expect(source().value).toBe('file')
  })

  test('an error from the plugin shows in the status', () => {
    fire('audition', { ...idle, error: 'Can\'t read notes.wav: not an audio file this app can open' })
    expect(status().textContent).toContain('notes.wav')
    expect(status().classList.contains('error')).toBe(true)
  })
})

describe('statusText', () => {
  test('loading, then rendering, then playing, then the last render', () => {
    expect(statusText({ ...idle, loading: true, rendering: true })).toBe('Loading…')
    expect(statusText({ ...idle, rendering: true, progress: 0.5 })).toBe('Rendering 50 %')
    expect(statusText({ ...idle, playing: true, position: 1, length: 60, note: 'cut at 60 s' })).toBe('1.0 / 60.0 s (cut at 60 s)')
    expect(statusText({ ...idle, lastRender: 'a.wav' })).toBe('Saved a.wav')
    expect(statusText(idle)).toBe('')
  })
})
