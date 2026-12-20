// A stand-in for the plugin side of JUCE's bridge, so the page can be tested
// without the plugin. Import it before anything from src/: JUCE's bridge
// reads window.__JUCE__ when it loads.
//
// It answers getParameterInfo with the example plugin's parameters, answers
// each relay's first request with a value, and records every event the page
// sends.

import type { ParameterInfo } from '../src/params'

export const parameters: ParameterInfo[] = [
  { id: 'gain', name: 'Gain', kind: 'slider', min: -60, max: 12, skew: 1, interval: 0.1, def: 0, label: 'dB' },
  { id: 'bypass', name: 'Bypass', kind: 'toggle', min: 0, max: 1, skew: 1, interval: 1, def: 0, label: '' },
  {
    id: 'channels', name: 'Channels', kind: 'choice', min: 0, max: 2, skew: 1, interval: 1, def: 0, label: '',
    choices: ['Stereo', 'Mono', 'Swap'],
  },
]

/** The values each relay reports first: gain -6 dB, bypass off, channels Mono. */
export const initialValues = { gain: -6, bypass: false, channels: 0.5 }

/** Every event the page sent, as [event ID, payload]. */
export const sent: [string, Record<string, unknown>][] = []

type Listener = (payload: unknown) => void
const listeners = new Map<string, Listener[]>()

/** Delivers an event to the page, as the plugin's emitEventIfBrowserIsVisible would. */
export function fire(eventId: string, payload: unknown): void {
  for (const listener of listeners.get(eventId) ?? []) listener(payload)
}

/** The events the page sent for one relay, such as "__juce__slidergain". */
export function sentTo(eventId: string): Record<string, unknown>[] {
  return sent.filter(([id]) => id === eventId).map(([, payload]) => payload)
}

function respond(eventId: string, payload: Record<string, unknown>): void {
  if (eventId === '__juce__invoke' && payload.name === 'getParameterInfo') {
    fire('__juce__complete', { promiseId: payload.resultId, result: parameters })
    return
  }

  if (payload.eventType !== 'requestInitialUpdate') return

  if (eventId === '__juce__slidergain') {
    fire(eventId, {
      eventType: 'propertiesChanged', start: -60, end: 12, skew: 1, name: 'Gain', label: 'dB',
      numSteps: 721, interval: 0.1, parameterIndex: 0,
    })
    fire(eventId, { eventType: 'valueChanged', value: initialValues.gain })
  } else if (eventId === '__juce__togglebypass') {
    fire(eventId, { eventType: 'valueChanged', value: initialValues.bypass })
  } else if (eventId === '__juce__comboBoxchannels') {
    fire(eventId, { eventType: 'propertiesChanged', name: 'Channels', parameterIndex: 2, choices: ['Stereo', 'Mono', 'Swap'] })
    fire(eventId, { eventType: 'valueChanged', value: initialValues.channels })
  }
}

window.__JUCE__ = {
  initialisationData: {
    __juce__platform: ['macos'],
    __juce__functions: ['getParameterInfo'],
    __juce__sliders: ['gain'],
    __juce__toggles: ['bypass'],
    __juce__comboBoxes: ['channels'],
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
