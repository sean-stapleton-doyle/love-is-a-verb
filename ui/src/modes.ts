import { getComboBoxState } from './juce/index.js'
import type { ParameterInfo } from './params'

// Shows each mode's own controls and hides the others' (docs/moorer.md,
// "The page"). A control or group marked data-modes="plate moorer" shows
// in those modes; one without the mark shows in all of them. The names are
// the mode parameter's choices, in lower case. A hidden control keeps its
// value.

/** The mode names a [data-modes] mark lists. */
export function modesOf(element: HTMLElement): string[] {
  return (element.dataset.modes ?? '').split(/\s+/).filter((name) => name !== '')
}

/** Hides every [data-modes] element under root that doesn't list `mode`. */
export function showMode(root: ParentNode, mode: string): void {
  for (const element of root.querySelectorAll<HTMLElement>('[data-modes]'))
    element.hidden = !modesOf(element).includes(mode)
}

/** Follows the mode parameter, from its first value on. */
export function bindModes(root: ParentNode, parameters: ParameterInfo[], id = 'mode'): void {
  const info = parameters.find((p) => p.id === id)
  if (!info?.choices) {
    console.warn(`There is no ${id} choice: every control stays shown`)
    return
  }

  const names = info.choices.map((choice) => choice.toLowerCase())
  const state = getComboBoxState(id)
  const show = () => { showMode(root, names[state.getChoiceIndex()] ?? names[0] ?? '') }

  state.valueChangedEvent.addListener(show)
  state.propertiesChangedEvent.addListener(show)
  show()
}
