import './style.css'
import { bindAudition } from './audition'
import { bindMeter } from './meter'
import { bindModes } from './modes'
import { bindParameters, hasBackend, type Formatter } from './params'

const percent: Formatter = (value) => `${String(Math.round(value * 100))} %`
const hertz: Formatter = (value) => (value >= 1000 ? `${(value / 1000).toFixed(1)} kHz` : `${String(Math.round(value))} Hz`)

/** How each parameter's value reads on the page, by parameter ID (see Source/Parameters.h). */
export const formats: Record<string, Formatter> = {
  predelay: (value) => `${String(Math.round(value))} ms`,
  bandwidth: (value, info) => (value >= info.max ? 'open' : hertz(value, info)),
  inputDiffusion: percent,
  decayTime: (value) => `${value < 10 ? value.toFixed(2) : value.toFixed(1)} s`,
  damping: (value, info) => (value >= info.max ? 'off' : hertz(value, info)),
  size: (value) => `${value.toFixed(2)}×`,
  modulationDepth: percent,
  modulationRate: (value) => `${value.toFixed(2)} Hz`,
  mix: percent,
  early: percent,
  width: percent,
  // The short unit's angle, 0° to 45° (docs/gerzon.md, "Delay lines and matrices").
  spread: (value) => `${String(Math.round(value * 45))}°`,
  // The share of reverberation in the network's output: 1 - D², D = 0.8 (1 - Balance).
  balance: (value) => `${String(Math.round(100 * (1 - (0.8 * (1 - value)) ** 2)))} % reverb`,
  grainAmount: percent,
  grainDuration: (value) => `${value.toFixed(1)} ms`,
  grainDensity: (value) => `${value.toFixed(1)} /s`,
  grainPosition: (value) => `${String(Math.round(value))} ms`,
  grainPositionSpray: (value) => `±${String(Math.round(value))} ms`,
  grainPitch: (value) => `${value > 0 ? '+' : ''}${value.toFixed(2)} st`,
  grainPitchSpray: (value) => `±${value.toFixed(2)} st`,
  grainPanSpray: percent,
}

function element(selector: string): HTMLElement {
  const found = document.querySelector<HTMLElement>(selector)
  if (!found) throw new Error(`The page has no ${selector}`)
  return found
}

async function start(): Promise<void> {
  if (!hasBackend()) {
    // A plain browser (pnpm dev opened directly): nothing to bind to.
    document.body.classList.add('no-backend')
    return
  }

  bindMeter(element('#meter-left'), element('#meter-right'))

  const parameters = await bindParameters(document, { format: formats })
  bindModes(document, parameters)

  // The test player, in the Standalone app only. A failure here mustn't
  // take the controls with it.
  try {
    await bindAudition(element('.audition'))
  } catch (error: unknown) {
    console.error(error)
  }
}

/** Resolves once the page is bound, or has failed to be; the page tests wait for it. */
export const ready: Promise<void> = start().catch((error: unknown) => {
  console.error(error)
})
