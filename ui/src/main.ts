// The fonts, bundled (docs/ui.md, "Fonts"): Latin only, the weights the page uses.
import '@fontsource/archivo/latin-500.css'
import '@fontsource/archivo/latin-700.css'
import '@fontsource/archivo/latin-900.css'
import '@fontsource/space-mono/latin-400.css'
import '@fontsource/space-mono/latin-700.css'
import './style.css'
import { bindAudition } from './audition'
import { bindIdle } from './idle'
import { bindLfos } from './lfos'
import { bindMeter } from './meter'
import { bindStyles } from './styles'
import { addSyncMenus, bindSync, canSync, onSyncChange, syncText } from './sync'
import { headDelay } from './tape'
import { bindAlgorithms, groupByFamily } from './algorithms'
import { bindPanel, milliseconds } from './panel'
import { bindParameters, hasBackend, type Formatter } from './params'
import { bindPlot, noteName } from './plot'

const percent: Formatter = (value) => `${String(Math.round(value * 100))} %`
const decibels: Formatter = (value) => `${value > 0 ? '+' : value < 0 ? '−' : ''}${Math.abs(value).toFixed(1)} dB`
const hertz: Formatter = (value) => (value >= 1000 ? `${(value / 1000).toFixed(1)} kHz` : `${String(Math.round(value))} Hz`)

/** The grain envelope's name at the four shapes that have one, else a percentage (docs/clouds-rings-beads.md, "Grain cards"). */
export const shapeName: Formatter = (value, info) => {
  const named = ([[0, 'Square'], [1 / 3, 'Decay'], [0.5, 'Bell'], [1, 'Reverse']] as const)
    .find(([at]) => Math.abs(value - at) <= 0.0201)
  return named ? named[1] : percent(value, info)
}

/** The taps' filter, by its cutoff, as tapLowpassCutoff and tapHighpassCutoff in Source/dsp/MultitapDelay.h. */
export const filterName: Formatter = (value, info) => {
  if (Math.abs(value) < 0.0005) return 'off'
  return value < 0 ? `LP ${hertz(20000 * 0.01 ** -value, info)}` : `HP ${hertz(20 * 250 ** value, info)}`
}

/** A slow speed: three figures, "0.167 Hz" or "1.50 Hz". */
const slowHertz: Formatter = (value) => `${value.toFixed(value < 0.9995 ? 3 : 2)} Hz`

/** An LFO's speed: the length of a cycle up to 1 Hz, then the rate. */
const cycle: Formatter = (value) => (value < 0.9995 ? `${(1 / value).toFixed(value > 0.1005 ? 1 : 0)} s` : `${value.toFixed(2)} Hz`)
const signedPercent: Formatter = (value) => {
  const whole = Math.round(value * 100)
  return `${whole > 0 ? '+' : whole < 0 ? '−' : ''}${String(Math.abs(whole))} %`
}

/** How each parameter's value reads on the page, by parameter ID (see Source/Parameters.h). */
export const formats: Record<string, Formatter> = {
  lfo1Rate: cycle,
  lfo2Rate: cycle,
  lfo1Amount: signedPercent,
  lfo2Amount: signedPercent,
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
  balance: (value) => `${String(Math.round(100 * (1 - (0.8 * (1 - value)) ** 2)))} % wet`,
  grainAmount: percent,
  grainDuration: milliseconds,
  grainDensity: (value) => `${value.toFixed(1)} /s`,
  grainBuffer: (value) => milliseconds(value * 1000),
  grainPosition: milliseconds,
  grainPositionSpray: (value) => `±${milliseconds(value)}`,
  grainPitch: (value) => `${value > 0 ? '+' : ''}${value.toFixed(2)} st`,
  grainPitchSpray: (value) => `±${value.toFixed(2)} st`,
  grainShape: shapeName,
  grainPanSpray: percent,
  tapTime: milliseconds,
  tapCount: (value) => String(Math.round(value)),
  tapFilter: filterName,
  grainFeedback: percent,
  grainReverse: percent,
  grainTone: hertz,
  grainDiffusion: percent,
  spectralWarp: (value) => `${value > 0 ? '+' : value < 0 ? '−' : ''}${String(Math.round(Math.abs(value) * 100))} %`,
  spectralShift: (value) => `${value > 0 ? '+' : ''}${value.toFixed(2)} st`,
  spectralPhase: percent,
  spectralRefresh: (value, info) => (value <= 0 ? 'held' : percent(value, info)),
  resonatorPitch: noteName,
  resonatorStructure: percent,
  resonatorBrightness: percent,
  resonatorPosition: percent,
  ambientDecay: (value) => `${value.toFixed(1)} s`,
  ambientBloom: (value) => (value < 0.005 ? 'at once' : milliseconds(value * 1000)),
  ambientShimmer: percent,
  ambientTone: (value, info) => (value >= info.max ? 'open' : hertz(value, info)),
  ambientLowCut: (value, info) => (value <= info.min ? 'off' : hertz(value, info)),
  ambientRate: slowHertz,
  ambientDepth: percent,
  expanseDecay: (value) => `${value.toFixed(1)} s`,
  expanseDelay: (value) => milliseconds(value * 1000),
  expanseWarp: percent,
  expanseDensity: percent,
  expanseRate: slowHertz,
  expanseDepth: percent,
  expanseTone: (value, info) => (value >= info.max ? 'open' : hertz(value, info)),
  expanseLowCut: (value, info) => (value <= info.min ? 'off' : hertz(value, info)),
  // The tape speed, read as head 1's delay (docs/tape-echo.md, "The page").
  repeatRate: (value) => `${String(Math.round(headDelay(0, value) * 1000))} ms`,
  intensity: percent,
  echoLevel: percent,
  springLevel: percent,
  wowFlutter: percent,
  bass: decibels,
  treble: decibels,
  inputDrive: decibels,
  tapeDrive: decibels,
}

/** The same, with a note length in place of the time where one sets it (docs/buffer-and-sync.md, "The page"). */
const syncedFormats = Object.fromEntries(
  Object.entries(formats).map(([id, format]): [string, Formatter] => [id, (value, info) => syncText(id) ?? format(value, info)]),
)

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

  addSyncMenus(document)
  const parameters = await bindParameters(document, {
    format: syncedFormats,
    follow: (id, show) => { if (canSync(id)) onSyncChange(show) },
  })
  const menu = element('#algorithm')
  if (menu instanceof HTMLSelectElement) groupByFamily(menu)
  bindStyles(document)
  const panel = bindPanel(document)

  let algorithm = 'plate'
  const dampingMax = parameters.find((p) => p.id === 'damping')?.max ?? 20000
  const redraw = bindPlot(element('.plot'), element('.caption'), () => algorithm, dampingMax)
  const refreshIdle = bindIdle(document, parameters, () => algorithm)
  bindLfos(document, () => algorithm)
  onSyncChange(() => {
    redraw()
    refreshIdle()
  })
  bindSync(document)
  bindAlgorithms(document, parameters, 'algorithm', (shown) => {
    algorithm = shown
    panel.algorithmChanged()
    redraw()
    refreshIdle()
  })

  // The test player, in the Standalone app only. A failure here mustn't
  // take the controls with it.
  try {
    await bindAudition(element('.audition'))
  } catch (error: unknown) {
    console.error(error)
  }
  panel.fit()
}

/** Resolves once the page is bound, or has failed to be; the page tests wait for it. */
export const ready: Promise<void> = start().catch((error: unknown) => {
  console.error(error)
})
