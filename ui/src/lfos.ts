// The LFOs' strip and their marks on the knobs they move (docs/lfos.md,
// "The page"). The editor sends where each LFO is with the meter event.

import { getComboBoxState, getSliderState, getToggleState } from './juce/index.js'

/** The Target choices by index, as LfoTarget in Source/dsp/Lfo.h. */
const targets = ['off', 'mix', 'tone', 'lowCut', 'width', 'echoDensity', 'shimmer', 'grainPosition', 'grainDensity', 'grainPitch'] as const
export type Target = (typeof targets)[number]

/** What decides whether a target can be heard. */
export interface Situation {
  algorithm: string
  taps: boolean
  grainsOn: boolean
  /** The grain Timing is a note length, which sets Density itself. */
  timed: boolean
  /** Ambient's Hold is on without Play over: nothing new gets in. */
  held: boolean
}

/** One LFO as the plugin reports it: its value, its place in the cycle, and the two values Random glides between. */
export interface LfoView {
  value: number
  phase: number
  from: number
  to: number
}

/** The parameter a target means in this algorithm and engine, as PluginProcessor::setAlgorithm uses it. */
export function movedParameter(target: Target, { algorithm, taps }: Pick<Situation, 'algorithm' | 'taps'>): string | undefined {
  switch (target) {
    case 'off': return undefined
    case 'mix': return 'mix'
    case 'tone':
      return ({ ambient: 'ambientTone', expanse: 'expanseTone', resonator: 'resonatorBrightness', 'tape-echo': 'treble' } as Record<string, string>)[algorithm] ?? 'damping'
    case 'lowCut': return ({ ambient: 'ambientLowCut', expanse: 'expanseLowCut' } as Record<string, string>)[algorithm]
    case 'width': return algorithm === 'plate' || algorithm === 'tape-echo' ? undefined : 'width'
    case 'echoDensity': return algorithm === 'expanse' ? 'expanseDensity' : undefined
    case 'shimmer': return algorithm === 'ambient' ? 'ambientShimmer' : undefined
    case 'grainPosition': return taps ? undefined : 'grainPosition'
    case 'grainDensity': return taps ? undefined : 'grainDensity'
    case 'grainPitch': return 'grainPitch'
  }
}

/** Why a target moves nothing just now, or '' if it does. Off gives no reason. */
export function whyStill(target: Target, now: Situation): string {
  if (target === 'off') return ''
  const grains = target.startsWith('grain')
  if (movedParameter(target, now) === undefined) return grains ? 'Not in Taps' : 'Not in this reverb'
  if (grains && !now.grainsOn) return 'Grains are off'
  if (target === 'grainDensity' && now.timed) return 'Set by Timing'
  if (now.held && ['tone', 'lowCut', 'shimmer'].includes(target)) return 'Held'
  return ''
}

/** One cycle of a shape as an SVG path, 84 x 34. Shapes by index: Sine, Triangle, Random. */
export function wavePath(shape: number, from = 0, to = 0): string {
  const steps = shape === 1 ? [0, 0.25, 0.75, 1] : [...Array(33).keys()].map((i) => i / 32)
  const at = (t: number) =>
    shape === 1 ? (t < 0.25 ? 4 * t : t < 0.75 ? 2 - 4 * t : 4 * t - 4)
      : shape === 2 ? from + (to - from) * (0.5 - 0.5 * Math.cos(Math.PI * t))
        : Math.sin(2 * Math.PI * t)
  return `M${steps.map((t) => `${across(t)} ${up(at(t))}`).join(' L')}`
}

const across = (phase: number) => (5 + 74 * phase).toFixed(1)
const up = (value: number) => (17 - 12 * value).toFixed(1)

/** What the page needs to know of the settings around the LFOs. */
export function readSituation(algorithm: string): Situation {
  return {
    algorithm,
    taps: getComboBoxState('grainEngine').getChoiceIndex() === 1,
    grainsOn: getToggleState('grainOn').getValue(),
    timed: getComboBoxState('grainTiming').getChoiceIndex() >= 2, // after Random and Even
    held: algorithm === 'ambient' && getToggleState('ambientHold').getValue() && !getToggleState('ambientPlayOver').getValue(),
  }
}

const lfos = [1, 2] as const

/** What LFO `n` is pointed at. */
export function targetOf(n: number): Target {
  return targets[getComboBoxState(`lfo${String(n)}Target`).getChoiceIndex()] ?? 'off'
}

/** Follows the plugin's LFOs: the curves and dots in the strip, and the marks on the knobs. */
export function bindLfos(root: Document, algorithm: () => string): void {
  let marked: HTMLElement[] = []

  window.__JUCE__.backend.addEventListener('meter', (payload) => {
    const views = (payload as { lfos?: LfoView[] }).lfos
    if (!views) return
    const now = readSituation(algorithm())
    const pushes = new Map<string, number>()

    for (const n of lfos) {
      const view = views[n - 1]
      if (!view) continue
      const shape = getComboBoxState(`lfo${String(n)}Shape`).getChoiceIndex()
      const strip = root.querySelector(`#lfo${String(n)}`)
      strip?.querySelector('[data-part="wave"]')?.setAttribute('d', wavePath(shape, view.from, view.to))
      const dot = strip?.querySelector('[data-part="dot"]')
      dot?.setAttribute('cx', across(view.phase))
      dot?.setAttribute('cy', up(view.value))

      const target = targetOf(n)
      const id = movedParameter(target, now)
      if (id === undefined || whyStill(target, now) !== '') continue
      const amount = getSliderState(`lfo${String(n)}Amount`).getScaledValue()
      // Half of the knob's travel each way at Amount 1.
      pushes.set(id, (pushes.get(id) ?? 0) + 0.5 * amount * view.value)
    }

    const moving: HTMLElement[] = []
    if (!getToggleState('bypass').getValue())
      for (const [id, push] of pushes)
        for (const knob of root.querySelectorAll<HTMLElement>(`.knob[data-param="${id}"]`)) {
          const moved = Math.min(1, Math.max(0, getSliderState(id).getNormalisedValue() + push))
          knob.style.setProperty('--moved', moved.toFixed(4))
          knob.classList.add('moved')
          moving.push(knob)
        }
    for (const knob of marked) if (!moving.includes(knob)) knob.classList.remove('moved')
    marked = moving
  })
}
