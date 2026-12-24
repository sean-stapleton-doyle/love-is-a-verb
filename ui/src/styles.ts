import { getComboBoxState } from './juce/index.js'

// Expanse's styles on the page (docs/algorithms-and-styles.md, "Styles"): the
// numbers the graph needs, the line that describes each, and what its Density
// knob is called.

export interface Style {
  name: string
  blurb: string
  /** Each line's length at Warp 1, as a share of Delay: left, right. */
  ratios: readonly (readonly number[])[]
  /** The entry's rise and its second entry, in Delays; 0 is none. */
  swell: number
  twin: number
  twinLevel: number
  /** Whether half the lines are an echo that feeds a reverb in the others. */
  halves: boolean
}

const spread = [
  [1, 0.8713, 0.7391, 0.6317, 0.5279, 0.4457, 0.3691, 0.3083],
  [1, 0.9287, 0.8039, 0.6833, 0.5741, 0.4871, 0.4073, 0.3347],
] as const
const plain = { ratios: spread, swell: 0, twin: 0, twinLevel: 0, halves: false }

/** As expanseStyles in Source/algorithms/Expanses.h, in the same order. */
export const styles: readonly [Style, ...Style[]] = [
  { ...plain, name: 'Wide', blurb: 'Sixteen long delays that feed each other. From one clean echo to a vast, slow wash.' },
  { ...plain, name: 'Gather', blurb: 'Echoes that start apart, multiply, and gather into a wash.' },
  { ...plain, name: 'Cluster', blurb: 'A thick, close reverb with a slower echo inside it.',
    ratios: [[1, 0.4127, 0.3011, 0.2203, 0.1607, 0.1171, 0.0853, 0.0619], [1, 0.4583, 0.3391, 0.2467, 0.1831, 0.1319, 0.0967, 0.0701]] },
  { ...plain, name: 'Swell', blurb: 'No attack: the sound rises over a few Delays, then falls away.', swell: 2.5 },
  { ...plain, name: 'Twins', blurb: 'Every echo comes as a pair, the second a little softer.', twin: 0.375, twinLevel: 0.8 },
  { ...plain, name: 'Halo', blurb: 'Clean, even echoes, each with a reverb around it. The Reverb knob sets how much.', halves: true,
    ratios: [[1, 0.8713, 0.7391, 0.6317, 0.113, 0.0691, 0.0419, 0.0257], [1, 0.9287, 0.8039, 0.6833, 0.0991, 0.0607, 0.0367, 0.0233]] },
]

/** The style at a place in the list; a spare place is the first. */
export const styleAt = (index: number): Style => styles[index] ?? styles[0]

/** Keeps the description and the Density knob's name in step with the Style menu. */
export function bindStyles(root: ParentNode): void {
  const state = getComboBoxState('expanseStyle')
  const show = () => {
    const style = styleAt(state.getChoiceIndex())
    const blurb = root.querySelector('#style-blurb')
    if (blurb) blurb.textContent = style.blurb
    const label = style.halves ? 'Reverb' : 'Density'
    const name = root.querySelector('#style-density')
    if (name) name.textContent = label
    root.querySelector('.knob[data-param="expanseDensity"]')?.setAttribute('aria-label', label)
  }
  state.valueChangedEvent.addListener(show)
  state.propertiesChangedEvent.addListener(show)
  show()
}
