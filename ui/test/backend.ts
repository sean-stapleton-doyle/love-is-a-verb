// A stand-in for the plugin side of JUCE's bridge, so the page can be tested
// without the plugin. Import it before anything from src/: JUCE's bridge
// reads window.__JUCE__ when it loads.
//
// It answers getParameterInfo with the plugin's parameters, answers
// each relay's first request with a value, answers the other native
// functions from `nativeFunctions`, and records every event the page sends.

import type { ParameterInfo } from '../src/params'

/** The skew JUCE's setSkewForCentre gives a range. */
function skewFor(min: number, max: number, centre: number): number {
  return Math.log(0.5) / Math.log((centre - min) / (max - min))
}

const frequencySkew = skewFor(1000, 20000, 4500)

/** The Sync menus' choices, as Source/Parameters.cpp makes them. */
export const syncChoices = ['Free', '1/32', '1/16T', '1/16', '1/16D', '1/8T', '1/8', '1/8D', '1/4T', '1/4', '1/4D', '1/2T', '1/2', '1/2D',
  '1 bar', '2 bars', '4 bars', '8 bars', '16 bars', '32 bars']

/** A menu's choices, then spares up to its fixed length, as Source/Parameters.cpp makes them. */
const withSpares = (choices: string[], places: number) =>
  [...choices, ...Array.from({ length: places - choices.length }, (_, i) => `Spare ${String(choices.length + i + 1)}`)]

export const parameters: ParameterInfo[] = [
  { id: 'bypass', name: 'Bypass', kind: 'toggle', min: 0, max: 1, skew: 1, interval: 1, def: 0, label: '' },
  { id: 'algorithm', name: 'Algorithm', kind: 'choice', min: 0, max: 31, skew: 1, interval: 1, def: 0, label: '',
    choices: withSpares(['Plate', 'Moorer', 'FDN', 'Gerzon', 'Tape echo', 'Expanse', 'Ambient', 'Spectral', 'Resonator'], 32) },
  { id: 'predelay', name: 'Predelay', kind: 'slider', min: 0, max: 500, skew: 1, interval: 0.1, def: 0, label: 'ms' },
  { id: 'bandwidth', name: 'Bandwidth', kind: 'slider', min: 1000, max: 20000, skew: frequencySkew, interval: 1, def: 20000, label: 'Hz' },
  { id: 'inputDiffusion', name: 'Input diffusion', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 1, label: '' },
  { id: 'decayTime', name: 'Decay', kind: 'slider', min: 0.2, max: 30, skew: skewFor(0.2, 30, 2), interval: 0.01, def: 2, label: 's' },
  { id: 'damping', name: 'Damping', kind: 'slider', min: 1000, max: 20000, skew: frequencySkew, interval: 1, def: 18000, label: 'Hz' },
  { id: 'modulationDepth', name: 'Modulation depth', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'modulationRate', name: 'Modulation rate', kind: 'slider', min: 0.1, max: 4, skew: 1, interval: 0.01, def: 1, label: 'Hz' },
  { id: 'size', name: 'Size', kind: 'slider', min: 0.5, max: 1.5, skew: 1, interval: 0.001, def: 1, label: '' },
  { id: 'mix', name: 'Mix', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.3, label: '' },
  { id: 'early', name: 'Early', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 1, label: '' },
  { id: 'width', name: 'Width', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 1, label: '' },
  { id: 'spread', name: 'Spread', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'balance', name: 'Balance', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 1, label: '' },
  { id: 'grainAmount', name: 'Grain amount', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'grainDuration', name: 'Grain duration', kind: 'slider', min: 5, max: 2000, skew: skewFor(5, 2000, 200), interval: 0.1, def: 300, label: 'ms' },
  { id: 'grainDensity', name: 'Grain density', kind: 'slider', min: 1, max: 200, skew: skewFor(1, 200, 30), interval: 0.1, def: 12, label: 'Hz' },
  {
    id: 'grainTiming', name: 'Grain timing', kind: 'choice', min: 0, max: 9, skew: 1, interval: 1, def: 0, label: '',
    choices: ['Random', 'Even', '1/2', '1/4', '1/4T', '1/8', '1/8T', '1/16', '1/16T', '1/32'],
  },
  { id: 'grainPosition', name: 'Grain position', kind: 'slider', min: 0, max: 6000, skew: skewFor(0, 6000, 500), interval: 0.1, def: 400, label: 'ms' },
  { id: 'grainBuffer', name: 'Grain buffer', kind: 'slider', min: 1, max: 60, skew: skewFor(1, 60, 10), interval: 0.01, def: 6, label: 's' },
  { id: 'grainPositionSpray', name: 'Grain position spray', kind: 'slider', min: 0, max: 2000, skew: skewFor(0, 2000, 200), interval: 0.1, def: 300, label: 'ms' },
  { id: 'grainPitch', name: 'Grain pitch', kind: 'slider', min: -12, max: 12, skew: 1, interval: 0.01, def: 0, label: 'st' },
  { id: 'grainPitchSpray', name: 'Grain pitch spray', kind: 'slider', min: 0, max: 12, skew: 1, interval: 0.01, def: 0, label: 'st' },
  { id: 'grainShape', name: 'Grain shape', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'grainPanSpray', name: 'Grain width', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.7, label: '' },
  { id: 'grainOn', name: 'Grains on', kind: 'toggle', min: 0, max: 1, skew: 1, interval: 1, def: 0, label: '' },
  { id: 'grainOrder', name: 'Grain order', kind: 'choice', min: 0, max: 2, skew: 1, interval: 1, def: 0, label: '', choices: ['Pre', 'Post', 'Parallel'] },
  { id: 'grainFeedback', name: 'Grain feedback', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.3, label: '' },
  { id: 'grainReverse', name: 'Grain reverse', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.25, label: '' },
  { id: 'grainFreeze', name: 'Grain freeze', kind: 'toggle', min: 0, max: 1, skew: 1, interval: 1, def: 0, label: '' },
  { id: 'grainTone', name: 'Grain tone', kind: 'slider', min: 1000, max: 20000, skew: skewFor(1000, 20000, 5000), interval: 1, def: 6000, label: 'Hz' },
  { id: 'grainDiffusion', name: 'Grain diffusion', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'grainEngine', name: 'Grain engine', kind: 'choice', min: 0, max: 1, skew: 1, interval: 1, def: 0, label: '', choices: ['Cloud', 'Taps'] },
  { id: 'tapTime', name: 'Tap time', kind: 'slider', min: 20, max: 1500, skew: skewFor(20, 1500, 300), interval: 0.1, def: 300, label: 'ms' },
  {
    id: 'tapSync', name: 'Tap sync', kind: 'choice', min: 0, max: 8, skew: 1, interval: 1, def: 5, label: '',
    choices: ['Free', '1/2', '1/4D', '1/4', '1/4T', '1/8D', '1/8', '1/8T', '1/16'],
  },
  { id: 'tapCount', name: 'Taps', kind: 'slider', min: 1, max: 8, skew: 1, interval: 1, def: 3, label: '' },
  { id: 'tapFilter', name: 'Tap filter', kind: 'slider', min: -1, max: 1, skew: 1, interval: 0.001, def: 0, label: '' },
  { id: 'spectralWarp', name: 'Spectral warp', kind: 'slider', min: -1, max: 1, skew: 1, interval: 0.001, def: 0, label: '' },
  { id: 'spectralShift', name: 'Spectral shift', kind: 'slider', min: -12, max: 12, skew: 1, interval: 0.01, def: 0, label: 'st' },
  { id: 'spectralPhase', name: 'Spectral phase', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'spectralRefresh', name: 'Spectral refresh', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 1, label: '' },
  { id: 'resonatorPitch', name: 'Resonator pitch', kind: 'slider', min: 24, max: 96, skew: 1, interval: 0.01, def: 48, label: '' },
  { id: 'resonatorStructure', name: 'Resonator structure', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.28, label: '' },
  { id: 'resonatorBrightness', name: 'Resonator brightness', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'resonatorPosition', name: 'Resonator position', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.3, label: '' },
  { id: 'ambientDecay', name: 'Ambient decay', kind: 'slider', min: 1, max: 60, skew: skewFor(1, 60, 10), interval: 0.1, def: 12, label: 's' },
  { id: 'ambientBloom', name: 'Ambient bloom', kind: 'slider', min: 0, max: 4, skew: skewFor(0, 4, 1), interval: 0.01, def: 0.8, label: 's' },
  { id: 'ambientShimmer', name: 'Ambient shimmer', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.25, label: '' },
  {
    id: 'ambientInterval', name: 'Ambient interval', kind: 'choice', min: 0, max: 3, skew: 1, interval: 1, def: 0, label: '',
    choices: ['Octave up', 'Fifth up', 'Oct + fifth', 'Octave down'],
  },
  { id: 'ambientTone', name: 'Ambient tone', kind: 'slider', min: 1000, max: 20000, skew: frequencySkew, interval: 1, def: 5000, label: 'Hz' },
  { id: 'ambientLowCut', name: 'Ambient low cut', kind: 'slider', min: 20, max: 500, skew: skewFor(20, 500, 120), interval: 1, def: 100, label: 'Hz' },
  { id: 'ambientRate', name: 'Ambient rate', kind: 'slider', min: 0.02, max: 5, skew: skewFor(0.02, 5, 0.3), interval: 0.001, def: 0.167, label: 'Hz' },
  { id: 'ambientDepth', name: 'Ambient depth', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.25, label: '' },
  { id: 'ambientHold', name: 'Ambient hold', kind: 'toggle', min: 0, max: 1, skew: 1, interval: 1, def: 0, label: '' },
  { id: 'ambientPlayOver', name: 'Ambient play over', kind: 'toggle', min: 0, max: 1, skew: 1, interval: 1, def: 1, label: '' },
  { id: 'lfo1Rate', name: 'LFO 1 rate', kind: 'slider', min: 0.01, max: 2, skew: skewFor(0.01, 2, 0.1), interval: 0.001, def: 0.05, label: 'Hz' },
  { id: 'lfo1Shape', name: 'LFO 1 shape', kind: 'choice', min: 0, max: 2, skew: 1, interval: 1, def: 0, label: '', choices: ['Sine', 'Triangle', 'Random'] },
  { id: 'lfo1Amount', name: 'LFO 1 amount', kind: 'slider', min: -1, max: 1, skew: 1, interval: 0.001, def: 0.25, label: '' },
  { id: 'lfo1Target', name: 'LFO 1 target', kind: 'choice', min: 0, max: 9, skew: 1, interval: 1, def: 0, label: '',
    choices: ['Off', 'Mix', 'Tone', 'Low cut', 'Width', 'Echo density', 'Shimmer', 'Grain position', 'Grain density', 'Grain pitch'] },
  { id: 'lfo2Rate', name: 'LFO 2 rate', kind: 'slider', min: 0.01, max: 2, skew: skewFor(0.01, 2, 0.1), interval: 0.001, def: 0.03, label: 'Hz' },
  { id: 'lfo2Shape', name: 'LFO 2 shape', kind: 'choice', min: 0, max: 2, skew: 1, interval: 1, def: 2, label: '', choices: ['Sine', 'Triangle', 'Random'] },
  { id: 'lfo2Amount', name: 'LFO 2 amount', kind: 'slider', min: -1, max: 1, skew: 1, interval: 0.001, def: 0.25, label: '' },
  { id: 'lfo2Target', name: 'LFO 2 target', kind: 'choice', min: 0, max: 9, skew: 1, interval: 1, def: 0, label: '',
    choices: ['Off', 'Mix', 'Tone', 'Low cut', 'Width', 'Echo density', 'Shimmer', 'Grain position', 'Grain density', 'Grain pitch'] },
  { id: 'expanseStyle', name: 'Expanse style', kind: 'choice', min: 0, max: 15, skew: 1, interval: 1, def: 0, label: '',
    choices: withSpares(['Wide', 'Gather', 'Cluster', 'Swell', 'Twins', 'Halo'], 16) },
  { id: 'expanseDecay', name: 'Expanse decay', kind: 'slider', min: 1, max: 120, skew: skewFor(1, 120, 15), interval: 0.1, def: 20, label: 's' },
  { id: 'expanseDelay', name: 'Expanse delay', kind: 'slider', min: 0.05, max: 2, skew: skewFor(0.05, 2, 0.5), interval: 0.001, def: 0.6, label: 's' },
  { id: 'expanseWarp', name: 'Expanse warp', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.6, label: '' },
  { id: 'expanseDensity', name: 'Expanse density', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.8, label: '' },
  { id: 'expanseRate', name: 'Expanse rate', kind: 'slider', min: 0.02, max: 5, skew: skewFor(0.02, 5, 0.3), interval: 0.001, def: 0.156, label: 'Hz' },
  { id: 'expanseDepth', name: 'Expanse depth', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.2, label: '' },
  { id: 'expanseTone', name: 'Expanse tone', kind: 'slider', min: 1000, max: 20000, skew: frequencySkew, interval: 1, def: 6000, label: 'Hz' },
  { id: 'expanseLowCut', name: 'Expanse low cut', kind: 'slider', min: 20, max: 500, skew: skewFor(20, 500, 120), interval: 1, def: 100, label: 'Hz' },
  {
    id: 'tapeHeads', name: 'Heads', kind: 'choice', min: 0, max: 6, skew: 1, interval: 1, def: 0, label: '',
    choices: ['1', '2', '3', '1+2', '2+3', '1+3', '1+2+3'],
  },
  { id: 'repeatRate', name: 'Repeat rate', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'intensity', name: 'Intensity', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.3, label: '' },
  { id: 'echoLevel', name: 'Echo', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.5, label: '' },
  { id: 'springLevel', name: 'Spring', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.3, label: '' },
  { id: 'bass', name: 'Bass', kind: 'slider', min: -10, max: 10, skew: 1, interval: 0.1, def: 0, label: 'dB' },
  { id: 'treble', name: 'Treble', kind: 'slider', min: -10, max: 10, skew: 1, interval: 0.1, def: 0, label: 'dB' },
  { id: 'inputDrive', name: 'Input', kind: 'slider', min: -12, max: 24, skew: 1, interval: 0.1, def: 0, label: 'dB' },
  { id: 'wowFlutter', name: 'Wow and flutter', kind: 'slider', min: 0, max: 1, skew: 1, interval: 0.001, def: 0.3, label: '' },
  { id: 'tapeDrive', name: 'Tape drive', kind: 'slider', min: -12, max: 12, skew: 1, interval: 0.1, def: 0, label: 'dB' },
  ...[
    ['grainBufferSync', 'Grain buffer sync'],
    ['grainPositionSync', 'Grain position snap'],
    ['grainDurationSync', 'Grain duration sync'],
    ['predelaySync', 'Predelay sync'],
    ['expanseDelaySync', 'Expanse delay sync'],
    ['ambientBloomSync', 'Ambient bloom sync'],
    ['tapeSync', 'Tape echo sync'],
    ['lfo1Sync', 'LFO 1 sync'],
    ['lfo2Sync', 'LFO 2 sync'],
  ].map(([id = '', name = '']): ParameterInfo => ({ id, name, kind: 'choice', min: 0, max: 31, skew: 1, interval: 1, def: 0, label: '', choices: withSpares(syncChoices, 32) })),
]

/**
 * The values each relay reports first: the defaults, except a 3 s decay time, damping off and mix 50 %.
 * A choice relay reports its index normalised to 0..1.
 */
export const initialValues: Record<string, number | boolean> = {
  ...Object.fromEntries(parameters.map((p) => [
    p.id,
    p.kind === 'toggle' ? p.def !== 0 : p.kind === 'choice' ? p.def / p.max : p.def,
  ])),
  decayTime: 3,
  damping: 20000,
  mix: 0.5,
}

/** Every event the page sent, as [event ID, payload]. */
export const sent: [string, Record<string, unknown>][] = []

/**
 * How the stand-in answers native functions other than getParameterInfo, by name.
 * By default it is not the Standalone app; a test replaces entries before loading the page.
 */
export const nativeFunctions: Record<string, (...params: unknown[]) => unknown> = {
  getHostInfo: () => ({ standalone: false }),
}

/** Every call to a function in nativeFunctions, as [name, params]. */
export const calls: [string, unknown[]][] = []

/** The calls the page made to one native function, as their params. */
export function callsTo(name: string): unknown[][] {
  return calls.filter(([n]) => n === name).map(([, params]) => params)
}

type Listener = (payload: unknown) => void
const listeners = new Map<string, Listener[]>()

/** Delivers an event to the page, as the plugin's emitEventIfBrowserIsVisible would. */
export function fire(eventId: string, payload: unknown): void {
  for (const listener of listeners.get(eventId) ?? []) listener(payload)
}

/** The events the page sent for one relay, such as "__juce__sliderdecay". */
export function sentTo(eventId: string): Record<string, unknown>[] {
  return sent.filter(([id]) => id === eventId).map(([, payload]) => payload)
}

function respond(eventId: string, payload: Record<string, unknown>): void {
  if (eventId === '__juce__invoke' && payload.name === 'getParameterInfo') {
    fire('__juce__complete', { promiseId: payload.resultId, result: parameters })
    return
  }

  const native = typeof payload.name === 'string' ? nativeFunctions[payload.name] : undefined
  if (eventId === '__juce__invoke' && native) {
    const params = Array.isArray(payload.params) ? (payload.params as unknown[]) : []
    calls.push([String(payload.name), params])
    fire('__juce__complete', { promiseId: payload.resultId, result: native(...params) })
    return
  }

  if (payload.eventType !== 'requestInitialUpdate') return

  for (const p of parameters) {
    if (p.kind === 'slider' && eventId === `__juce__slider${p.id}`) {
      fire(eventId, {
        eventType: 'propertiesChanged', start: p.min, end: p.max, skew: p.skew, name: p.name, label: p.label,
        numSteps: Math.round((p.max - p.min) / p.interval) + 1, interval: p.interval, parameterIndex: parameters.indexOf(p),
      })
      fire(eventId, { eventType: 'valueChanged', value: initialValues[p.id] })
    } else if (p.kind === 'toggle' && eventId === `__juce__toggle${p.id}`) {
      fire(eventId, { eventType: 'valueChanged', value: initialValues[p.id] })
    } else if (p.kind === 'choice' && eventId === `__juce__comboBox${p.id}`) {
      fire(eventId, { eventType: 'propertiesChanged', name: p.name, parameterIndex: parameters.indexOf(p), choices: p.choices })
      fire(eventId, { eventType: 'valueChanged', value: initialValues[p.id] })
    }
  }
}

window.__JUCE__ = {
  initialisationData: {
    __juce__platform: ['macos'],
    __juce__functions: [
      'getParameterInfo', 'getHostInfo', 'auditionSources', 'auditionSelect', 'auditionOpenFile',
      'auditionPlay', 'auditionStop', 'auditionSet', 'auditionRender', 'auditionReveal',
    ],
    __juce__sliders: parameters.filter((p) => p.kind === 'slider').map((p) => p.id),
    __juce__toggles: parameters.filter((p) => p.kind === 'toggle').map((p) => p.id),
    __juce__comboBoxes: parameters.filter((p) => p.kind === 'choice').map((p) => p.id),
  },
  backend: {
    addEventListener(eventId, fn) {
      const list = listeners.get(eventId) ?? []
      list.push(fn)
      listeners.set(eventId, list)
      return [eventId, list.length - 1]
    },
    removeEventListener() {},
    emitEvent(eventId, payload) {
      sent.push([eventId, payload as Record<string, unknown>])
      // The plugin answers asynchronously.
      setTimeout(() => { respond(eventId, payload as Record<string, unknown>) }, 0)
    },
  },
}
