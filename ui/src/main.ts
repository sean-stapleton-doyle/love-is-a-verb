import './style.css'
import { bindAudition } from './audition'
import { bindMeter } from './meter'
import { bindParameters, hasBackend, type Formatter } from './params'

const percent: Formatter = (value) => `${String(Math.round(value * 100))} %`
const hertz: Formatter = (value) => (value >= 1000 ? `${(value / 1000).toFixed(1)} kHz` : `${String(Math.round(value))} Hz`)

/** How each parameter's value reads on the page, by parameter ID (see Source/Parameters.h). */
export const formats: Record<string, Formatter> = {
  predelay: (value) => `${String(Math.round(value))} ms`,
  bandwidth: (value, info) => (value >= info.max ? 'open' : hertz(value, info)),
  inputDiffusion: percent,
  decay: (value) => value.toFixed(2),
  damping: (value, info) => (value >= info.max ? 'off' : hertz(value, info)),
  size: (value) => `${value.toFixed(2)}×`,
  modulationDepth: percent,
  modulationRate: (value) => `${value.toFixed(2)} Hz`,
  mix: percent,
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

  await bindParameters(document, { format: formats })

  // The test player, in the Standalone app only. A failure here mustn't
  // take the controls with it.
  try {
    await bindAudition(element('.audition'))
  } catch (error: unknown) {
    console.error(error)
  }
}

start().catch((error: unknown) => {
  console.error(error)
})
