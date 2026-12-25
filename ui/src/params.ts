// Binds the page's controls to the plugin's parameters by parameter ID.
//
// Mark a control with data-param="<id>" and call bindParameters() once. The
// kind of control decides how it is bound:
//
//   <div role="slider" data-param="gain">     a knob: drag up and down,
//                                              double-click for the default,
//                                              arrow keys to nudge
//   <input type="range" data-param="gain">    a plain slider
//   <button data-param="bypass">              a toggle (aria-pressed)
//   <select data-param="channels">            a choice (options are filled in)
//   <div data-param="order">                  a choice as buttons, one for each
//     <button data-choice="0">                 index shown (aria-pressed)
//
// An element with data-param-value="<id>" shows the parameter's value as text.
//
// The live values come from JUCE's relays (Source/editor/WebBindings.h); the
// ranges, defaults, units and choices come from the getParameterInfo native
// function, since the relays don't carry them all.

import {
  getComboBoxState,
  getNativeFunction,
  getSliderState,
  getToggleState,
  type SliderState,
} from './juce/index.js'

/** One parameter as getParameterInfo describes it (see describeParameters in C++). */
export interface ParameterInfo {
  id: string
  name: string
  kind: 'slider' | 'toggle' | 'choice'
  min: number
  max: number
  skew: number
  interval: number
  /** The default, in the parameter's own units. */
  def: number
  /** The unit, such as "dB". */
  label: string
  choices?: string[]
}

export type Formatter = (value: number, info: ParameterInfo) => string

export interface BindOptions {
  /** Text for a parameter's value, by parameter ID. The default shows the value and its unit. */
  format?: Record<string, Formatter>
  /** Called with each slider's redraw, for text that depends on more than its own value. */
  follow?: (id: string, show: () => void) => void
  /** Knob travel for a full sweep, in pixels. Shift makes it ten times finer. */
  dragPixels?: number
}

/** True when the page runs inside the plugin rather than in a plain browser. */
export function hasBackend(): boolean {
  return window.__JUCE__.initialisationData.__juce__functions.includes('getParameterInfo')
}

export async function fetchParameterInfo(): Promise<ParameterInfo[]> {
  const info = await getNativeFunction('getParameterInfo')()
  if (!Array.isArray(info)) throw new Error('getParameterInfo did not return a list')
  return info as ParameterInfo[]
}

/** Binds every [data-param] control under root. Returns the parameter list. */
export async function bindParameters(root: ParentNode = document, options: BindOptions = {}): Promise<ParameterInfo[]> {
  const parameters = await fetchParameterInfo()
  const byId = new Map(parameters.map((p) => [p.id, p]))

  for (const element of root.querySelectorAll<HTMLElement>('[data-param]')) {
    const id = element.dataset.param ?? ''
    const info = byId.get(id)

    if (!info) {
      console.warn(`data-param="${id}" names no parameter`)
      continue
    }

    const displays = [...root.querySelectorAll<HTMLElement>(`[data-param-value="${CSS.escape(id)}"]`)]
    const format = options.format?.[id] ?? defaultFormat

    if (info.kind === 'slider') {
      const show = bindSlider(element, info, displays, format, options.dragPixels ?? 200)
      options.follow?.(id, show)
    }
    else if (info.kind === 'toggle') bindToggle(element, info)
    else bindChoice(element, info)
  }

  return parameters
}

export function defaultFormat(value: number, info: ParameterInfo): string {
  const decimals = info.interval > 0 ? Math.max(0, -Math.floor(Math.log10(info.interval))) : 2
  return info.label ? `${value.toFixed(decimals)} ${info.label}` : value.toFixed(decimals)
}

/** The normalised (0..1) position of a value, as JUCE's NormalisableRange computes it. */
export function toNormalised(value: number, info: ParameterInfo): number {
  const proportion = (value - info.min) / (info.max - info.min)
  return Math.pow(Math.min(1, Math.max(0, proportion)), info.skew)
}

function bindSlider(
  element: HTMLElement,
  info: ParameterInfo,
  displays: HTMLElement[],
  format: Formatter,
  dragPixels: number,
): () => void {
  const state = getSliderState(info.id)

  const show = () => {
    const value = state.getScaledValue()
    const text = format(value, info)
    element.style.setProperty('--value', String(state.getNormalisedValue()))
    if (element instanceof HTMLInputElement) element.value = String(state.getNormalisedValue())
    element.setAttribute('aria-valuenow', String(value))
    element.setAttribute('aria-valuetext', text)
    for (const display of displays) display.textContent = text
  }

  state.valueChangedEvent.addListener(show)
  state.propertiesChangedEvent.addListener(show)
  show()

  if (element instanceof HTMLInputElement) {
    element.min = '0'
    element.max = '1'
    element.step = 'any'
    element.addEventListener('pointerdown', () => { state.sliderDragStarted() })
    element.addEventListener('pointerup', () => { state.sliderDragEnded() })
    element.addEventListener('input', () => { state.setNormalisedValue(Number(element.value)) })
    return show
  }

  bindKnob(element, info, state, dragPixels)
  return show
}

function bindKnob(element: HTMLElement, info: ParameterInfo, state: SliderState, dragPixels: number): void {
  element.tabIndex = 0
  element.setAttribute('aria-valuemin', String(info.min))
  element.setAttribute('aria-valuemax', String(info.max))
  // The markup may name the knob for its algorithm ("Half decay"); else the parameter's name.
  if (!element.hasAttribute('aria-label')) element.setAttribute('aria-label', info.name)

  // One gesture per interaction, so the host records one automation change.
  const nudge = (to: number) => {
    state.sliderDragStarted()
    state.setNormalisedValue(Math.min(1, Math.max(0, to)))
    state.sliderDragEnded()
  }

  let drag: { y: number; from: number } | null = null

  element.addEventListener('pointerdown', (event) => {
    element.setPointerCapture(event.pointerId)
    drag = { y: event.clientY, from: state.getNormalisedValue() }
    state.sliderDragStarted()
  })

  element.addEventListener('pointermove', (event) => {
    if (!drag) return
    const pixels = event.shiftKey ? dragPixels * 10 : dragPixels
    const to = drag.from + (drag.y - event.clientY) / pixels
    state.setNormalisedValue(Math.min(1, Math.max(0, to)))
  })

  const end = () => {
    if (!drag) return
    drag = null
    state.sliderDragEnded()
  }

  element.addEventListener('pointerup', end)
  element.addEventListener('pointercancel', end)
  element.addEventListener('dblclick', () => { nudge(toNormalised(info.def, info)) })

  element.addEventListener('keydown', (event) => {
    const step = event.shiftKey ? 0.1 : 0.01
    const now = state.getNormalisedValue()

    if (event.key === 'ArrowUp' || event.key === 'ArrowRight') nudge(now + step)
    else if (event.key === 'ArrowDown' || event.key === 'ArrowLeft') nudge(now - step)
    else if (event.key === 'Home') nudge(0)
    else if (event.key === 'End') nudge(1)
    else return

    event.preventDefault()
  })
}

function bindToggle(element: HTMLElement, info: ParameterInfo): void {
  const state = getToggleState(info.id)
  const show = () => { element.setAttribute('aria-pressed', String(state.getValue())) }

  state.valueChangedEvent.addListener(show)
  show()
  element.addEventListener('click', () => { state.setValue(!state.getValue()) })
}

/** Whether a choice only keeps a place for a later one (docs/algorithms-and-styles.md, "Room to grow"). */
export const isSpare = (choice: string) => /^Spare \d+$/.test(choice)

function bindChoice(element: HTMLElement, info: ParameterInfo): void {
  const state = getComboBoxState(info.id)

  if (!(element instanceof HTMLSelectElement)) {
    const buttons = [...element.querySelectorAll<HTMLElement>('[data-choice]')]
    if (buttons.length === 0) console.warn(`data-param="${info.id}" is a choice: bind it to a <select> or to buttons`)
    const showButtons = () => {
      const index = String(state.getChoiceIndex())
      for (const button of buttons) button.setAttribute('aria-pressed', String(button.dataset.choice === index))
    }
    state.valueChangedEvent.addListener(showButtons)
    state.propertiesChangedEvent.addListener(showButtons)
    showButtons()
    for (const button of buttons)
      button.addEventListener('click', () => { state.setChoiceIndex(Number(button.dataset.choice)) })
    return
  }

  element.replaceChildren(
    ...(info.choices ?? []).flatMap((choice, index) => {
      if (isSpare(choice)) return []
      const option = document.createElement('option')
      option.value = String(index)
      option.textContent = choice
      return [option]
    }),
  )

  // A host can still pick a spare, which sounds like the first choice.
  const show = () => {
    const index = state.getChoiceIndex()
    element.value = isSpare(info.choices?.[index] ?? '') ? '0' : String(index)
  }

  state.valueChangedEvent.addListener(show)
  state.propertiesChangedEvent.addListener(show)
  show()
  element.addEventListener('change', () => { state.setChoiceIndex(Number(element.value)) })
}
