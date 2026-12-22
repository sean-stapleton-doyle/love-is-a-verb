// The panel's own behaviour (docs/ui.md): zooming it to fit the window, the
// two bands in the order the sound flows, and what follows a change of mode.

import { getComboBoxState, getToggleState } from './juce/index.js'

/** The panel's design size, and the test player card's height under it. */
export const design = { width: 1040, height: 756, player: 140 }

/** The zoom that fits a design of width x height into a window, keeping its proportions. */
export function fitZoom(windowWidth: number, windowHeight: number, width: number, height: number): number {
  return Math.min(windowWidth / width, windowHeight / height)
}

/** A time in milliseconds: seconds from 1 s up, whole milliseconds from 10 ms, tenths below. */
export function milliseconds(value: number): string {
  if (value >= 1000) return `${(value / 1000).toFixed(2)} s`
  return value >= 10 ? `${String(Math.round(value))} ms` : `${value.toFixed(1)} ms`
}

/** What each Order means, by its index: Pre, Post, Parallel (docs/grains.md, "Order"). */
export const flows = ['The reverb hears the grains', 'The grains hear the reverb', 'Both hear the input'] as const

export interface Panel {
  /** Call when the mode changes: names the Decay knob for the mode (the tape echo hides it). */
  modeChanged(): void
  /** Zooms the panel to the window; call after anything that changes its height. */
  fit(): void
}

function need(root: ParentNode, selector: string): HTMLElement {
  const found = root.querySelector<HTMLElement>(selector)
  if (!found) throw new Error(`The page has no ${selector}`)
  return found
}

export function bindPanel(root: Document): Panel {
  const scaler = need(root, '.scaler')
  const grains = need(root, '#grains')
  const strip = need(root, '#order')
  const reverb = need(root, '#reverb')
  const flow = need(root, '#flow')
  const onButton = need(root, '#grains-on')
  const hero = need(root, '.knob.big[data-param="decayTime"]')
  const heroControl = hero.closest('.control') ?? root
  const player = root.querySelector<HTMLElement>('.audition')

  const on = getToggleState('grainOn')
  const showOn = () => {
    grains.classList.toggle('off', !on.getValue())
    onButton.textContent = on.getValue() ? 'On' : 'Off'
  }
  on.valueChangedEvent.addListener(showOn)
  showOn()

  // Each engine's cards, the shared Feedback card apart, and the knobs the
  // tempo sets, which grey but keep their values.
  const engine = getComboBoxState('grainEngine')
  const showEngine = () => {
    const shown = engine.getChoiceIndex() === 1 ? 'taps' : 'cloud'
    for (const card of grains.querySelectorAll<HTMLElement>('[data-engines]')) card.hidden = card.dataset.engines !== shown
  }
  const greyWhile = (knob: string, menu: string, byTempo: (index: number) => boolean) => {
    const control = need(grains, `.knob[data-param="${knob}"]`).closest('.control')
    const choice = getComboBoxState(menu)
    const show = () => control?.classList.toggle('by-tempo', byTempo(choice.getChoiceIndex()))
    choice.valueChangedEvent.addListener(show)
    choice.propertiesChangedEvent.addListener(show)
    show()
  }
  engine.valueChangedEvent.addListener(showEngine)
  engine.propertiesChangedEvent.addListener(showEngine)
  showEngine()
  greyWhile('grainDensity', 'grainTiming', (index) => index >= 2) // after Random and Even
  greyWhile('tapTime', 'tapSync', (index) => index >= 1) // after Free

  // Post puts the reverb first. The bands move in the document, so the Tab
  // order follows; a moved element loses its focus, so it is given back. A
  // knob being dragged can't move (its drag would never end): the bands wait
  // for the button to come up.
  const order = getComboBoxState('grainOrder')
  let held = false
  const showOrder = () => {
    const index = order.getChoiceIndex()
    flow.textContent = flows[index] ?? ''
    const [first, last] = index === 1 ? [reverb, grains] : [grains, reverb]
    if (held || strip.previousElementSibling === first) return
    const focused = root.activeElement
    strip.before(first)
    strip.after(last)
    if (focused instanceof HTMLElement && focused !== root.body) focused.focus()
  }
  const release = () => {
    held = false
    showOrder()
  }
  root.addEventListener('pointerdown', () => { held = true })
  root.addEventListener('pointerup', release)
  root.addEventListener('pointercancel', release)
  order.valueChangedEvent.addListener(showOrder)
  order.propertiesChangedEvent.addListener(showOrder)
  showOrder()

  const fit = () => {
    const height = design.height + (player && !player.hidden ? design.player : 0)
    const zoom = fitZoom(window.innerWidth, window.innerHeight, design.width, height)
    // A transform, not CSS zoom: WebKit draws no zoomed text under 9 px, so
    // in a small window the labels would outgrow their cards.
    const x = Math.max(0, (window.innerWidth - design.width * zoom) / 2)
    scaler.style.setProperty('transform', `translateX(${x.toFixed(2)}px) scale(${String(zoom)})`)
  }
  window.addEventListener('resize', fit)
  fit()

  return {
    modeChanged() {
      // The Decay knob is named as its label shows it for this mode.
      const name = [...heroControl.querySelectorAll<HTMLElement>('.hero-name')].find((element) => !element.hidden)
      hero.setAttribute('aria-label', name?.textContent ?? 'Decay')
    },
    fit,
  }
}
