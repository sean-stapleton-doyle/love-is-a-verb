// The panel's own behaviour (docs/ui.md): zooming it to fit the window, the
// Grains view, and what follows a change of mode.

import { getComboBoxState, getSliderState, getToggleState } from './juce/index.js'

/** The panel's design size, and the test player card's height under it. */
export const design = { width: 1040, height: 540, player: 140 }

/** The zoom that fits a design of width x height into a window, keeping its proportions. */
export function fitZoom(windowWidth: number, windowHeight: number, width: number, height: number): number {
  return Math.min(windowWidth / width, windowHeight / height)
}

/** A time in milliseconds: seconds from 1 s up, whole milliseconds from 10 ms, tenths below. */
export function milliseconds(value: number): string {
  if (value >= 1000) return `${(value / 1000).toFixed(2)} s`
  return value >= 10 ? `${String(Math.round(value))} ms` : `${value.toFixed(1)} ms`
}

/** The text beside the Grains switch: off, or the order and Amount, Density and Duration (docs/grains.md, "The page"). */
export function grainsSummary(on: boolean, order: string, amount: number, density: number, duration: number): string {
  if (!on) return 'off'
  return `${order} · ${String(Math.round(amount * 100))} % · ${String(Math.round(density))} /s · ${milliseconds(duration)}`
}

export interface Panel {
  /** Call when the mode changes: closes the Grains view and names the Decay knob for the mode (the tape echo hides it). */
  modeChanged(mode: string): void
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
  const modeGroups = need(root, '.mode-groups')
  const grains = need(root, '#grains')
  const toggle = need(root, '#grains-toggle')
  const summary = need(root, '#grains-summary')
  const hero = need(root, '.knob.big[data-param="decayTime"]')
  const heroControl = hero.closest('.control') ?? root
  const player = root.querySelector<HTMLElement>('.audition')
  let modeName = ''

  const showGrains = (open: boolean) => {
    grains.hidden = !open
    modeGroups.hidden = open
    toggle.setAttribute('aria-expanded', String(open))
    toggle.textContent = open ? `Back to ${modeName}` : 'Grains'
  }
  toggle.addEventListener('click', () => { showGrains(toggle.getAttribute('aria-expanded') !== 'true') })

  const on = getToggleState('grainOn')
  const order = getComboBoxState('grainOrder')
  const amount = getSliderState('grainAmount')
  const density = getSliderState('grainDensity')
  const duration = getSliderState('grainDuration')
  const summarise = () => {
    const orderName = order.properties.choices[order.getChoiceIndex()] ?? ''
    summary.textContent = grainsSummary(on.getValue(), orderName, amount.getScaledValue(), density.getScaledValue(), duration.getScaledValue())
  }
  for (const state of [on, order, amount, density, duration]) {
    state.valueChangedEvent.addListener(summarise)
    state.propertiesChangedEvent.addListener(summarise)
  }
  summarise()

  const fit = () => {
    const height = design.height + (player && !player.hidden ? design.player : 0)
    const zoom = fitZoom(window.innerWidth, window.innerHeight, design.width, height)
    scaler.style.setProperty('zoom', String(zoom))
  }
  window.addEventListener('resize', fit)
  fit()

  return {
    modeChanged(mode: string) {
      // The mode's name as the header's sticker shows it; the Decay knob's as its label does.
      const shown = (within: ParentNode, selector: string) =>
        [...within.querySelectorAll<HTMLElement>(selector)].find((element) => !element.hidden)?.textContent ?? ''
      modeName = shown(root, '.mode-name') || mode
      hero.setAttribute('aria-label', shown(heroControl, '.hero-name') || 'Decay')
      showGrains(false)
    },
    fit,
  }
}
