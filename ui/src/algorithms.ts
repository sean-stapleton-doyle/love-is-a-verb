import { getComboBoxState } from './juce/index.js'
import { isSpare, type ParameterInfo } from './params'

// Shows each algorithm's own controls and hides the others' (docs/ui.md,
// "Each algorithm's groups"). A control or group marked data-algorithms="plate moorer" shows
// in those algorithms; one without the mark shows in all of them. The names are
// the algorithm parameter's choices, in lower case with hyphens for spaces
// ("tape-echo"). A hidden control keeps its value.

/** The menu's headings (docs/algorithms-and-styles.md, "Families"), with the algorithms' choice names. */
export const families: readonly (readonly [string, readonly string[]])[] = [
  ['Rooms', ['Plate', 'Moorer', 'FDN', 'Gerzon']],
  ['Echoes', ['Tape echo', 'Expanse']],
  ['Textures', ['Ambient', 'Spectral', 'Resonator']],
]

/** Puts a filled Algorithm menu's options under their families; one without a family stays at the end. */
export function groupByFamily(menu: HTMLSelectElement): void {
  const chosen = menu.value
  const options = [...menu.options]
  const groups = families.map(([family, names]) => {
    const group = document.createElement('optgroup')
    group.label = family
    group.append(...names.flatMap((name) => options.filter((option) => option.textContent === name)))
    return group
  })
  menu.prepend(...groups)
  menu.value = chosen
}

/** The algorithm names a [data-algorithms] mark lists. */
export function algorithmsOf(element: HTMLElement): string[] {
  return (element.dataset.algorithms ?? '').split(/\s+/).filter((name) => name !== '')
}

/**
 * Hides every [data-algorithms] element under root that doesn't list `algorithm`, and
 * sets data-algorithm on every element that carries one (the stage, whose colours
 * follow it: docs/ui.md, "Look").
 */
export function showAlgorithm(root: ParentNode, algorithm: string): void {
  for (const element of root.querySelectorAll<HTMLElement>('[data-algorithms]'))
    element.hidden = !algorithmsOf(element).includes(algorithm)
  for (const element of root.querySelectorAll<HTMLElement>('[data-algorithm]'))
    element.dataset.algorithm = algorithm
}

/** Follows the algorithm parameter, from its first value on; `onChange` hears each algorithm shown. */
export function bindAlgorithms(
  root: ParentNode,
  parameters: ParameterInfo[],
  id = 'algorithm',
  onChange?: (algorithm: string) => void,
): void {
  const info = parameters.find((p) => p.id === id)
  if (!info?.choices) {
    console.warn(`There is no ${id} choice: every control stays shown`)
    return
  }

  const names = info.choices.map((choice) => choice.toLowerCase().replace(/\s+/g, '-'))
  const state = getComboBoxState(id)
  const show = () => {
    const index = state.getChoiceIndex()
    const algorithm = names[isSpare(info.choices?.[index] ?? '') ? 0 : index] ?? names[0] ?? ''
    showAlgorithm(root, algorithm)
    onChange?.(algorithm)
  }

  state.valueChangedEvent.addListener(show)
  state.propertiesChangedEvent.addListener(show)
  show()
}
