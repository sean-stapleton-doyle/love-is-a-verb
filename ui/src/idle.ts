// Greys every control that does nothing just now (docs/ui.md, "Greyed
// controls"). A greyed control still turns and keeps its value, so it can be
// set before what it waits for is switched on.

import { getComboBoxState, getSliderState, getToggleState } from './juce/index.js'
import { readSituation, targetOf, whyStill } from './lfos'
import type { ParameterInfo } from './params'

/** The IDs of the parameters that nothing would hear a change of. */
export function idleParameters(algorithm: string): Set<string> {
  const value = (id: string) => getSliderState(id).getScaledValue()
  const on = (id: string) => getToggleState(id).getValue()
  const now = readSituation(algorithm)
  const idle = new Set<string>()
  const idleWhen = (condition: boolean, ...ids: string[]) => { if (condition) for (const id of ids) idle.add(id) }

  // The tempo sets these.
  idleWhen(now.timed, 'grainDensity')
  idleWhen(getComboBoxState('tapSync').getChoiceIndex() >= 1, 'tapTime') // after Free
  // Freeze and the engine stay: Freeze holds what was played even while the grains are off.
  idleWhen(!now.grainsOn, 'grainOrder')

  // A speed, with no movement to have it.
  idleWhen(value('modulationDepth') <= 0, 'modulationRate')
  idleWhen(value('ambientDepth') <= 0, 'ambientRate')
  idleWhen(value('expanseDepth') <= 0, 'expanseRate')

  // Ambient: an LFO can still open a closed Shimmer.
  const opened = [1, 2].some((n) => targetOf(n) === 'shimmer' && value(`lfo${String(n)}Amount`) !== 0)
  idleWhen(value('ambientShimmer') <= 0 && !opened, 'ambientInterval')
  idleWhen(!on('ambientHold'), 'ambientPlayOver')
  // Held, the tank is closed and doesn't fade; it still stretches, drifts and widens.
  idleWhen(now.held, 'ambientDecay', 'ambientBloom', 'ambientShimmer', 'ambientInterval', 'ambientTone', 'ambientLowCut', 'predelay')

  for (const n of [1, 2]) {
    const target = targetOf(n)
    const still = target === 'off' || whyStill(target, now) !== ''
    const lfo = `lfo${String(n)}`
    idleWhen(still, `${lfo}Amount`)
    idleWhen(still || value(`${lfo}Amount`) === 0, `${lfo}Rate`, `${lfo}Shape`)
  }
  return idle
}

/** Keeps the greying up to date. Returns a refresh, for when the algorithm shown changes. */
export function bindIdle(root: Document, parameters: ParameterInfo[], algorithm: () => string): () => void {
  const controls = [...root.querySelectorAll<HTMLElement>('[data-param]:not(.sync)')]
  const panel = root.querySelector('.stage')

  const show = () => {
    const idle = idleParameters(algorithm())
    for (const element of controls) (element.closest('.control') ?? element).classList.toggle('idle', idle.has(element.dataset.param ?? ''))
    root.querySelector('#flow')?.classList.toggle('idle', idle.has('grainOrder'))
    panel?.classList.toggle('bypassed', getToggleState('bypass').getValue())

    const now = readSituation(algorithm())
    for (const n of [1, 2]) {
      const strip = root.querySelector(`#lfo${String(n)}`)
      const target = targetOf(n)
      const why = whyStill(target, now)
      strip?.classList.toggle('still', target === 'off' || why !== '')
      const note = strip?.querySelector<HTMLElement>('.lfo-note')
      if (note) {
        note.textContent = why
        note.hidden = why === ''
      }
      // An SVG element has no `hidden` property, only the attribute.
      strip?.querySelector('.swing')?.toggleAttribute('hidden', why !== '')
    }
  }

  for (const { id, kind } of parameters) {
    if (kind === 'slider') getSliderState(id).valueChangedEvent.addListener(show)
    else if (kind === 'toggle') getToggleState(id).valueChangedEvent.addListener(show)
    else {
      getComboBoxState(id).valueChangedEvent.addListener(show)
      getComboBoxState(id).propertiesChangedEvent.addListener(show)
    }
  }
  show()
  return show
}
