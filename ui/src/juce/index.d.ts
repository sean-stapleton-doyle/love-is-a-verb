// Types for JUCE 8.0.6's JavaScript bridge (index.js beside this file, copied
// unchanged from modules/juce_gui_extra/native/javascript). They cover the
// exports and the parts of window.__JUCE__ that the page uses.

export interface ListenerList {
  addListener(fn: () => void): number;
  removeListener(id: number): void;
}

/** Mirrors a juce::WebSliderRelay: a float parameter. */
export interface SliderState {
  readonly name: string;
  readonly properties: {
    start: number;
    end: number;
    skew: number;
    name: string;
    label: string;
    numSteps: number;
    interval: number;
    parameterIndex: number;
  };
  readonly valueChangedEvent: ListenerList;
  readonly propertiesChangedEvent: ListenerList;
  /** The value in the parameter's own units (dB, Hz, ...). */
  getScaledValue(): number;
  /** The value in 0..1, as AudioProcessorParameter::getValue() gives it. */
  getNormalisedValue(): number;
  setNormalisedValue(value: number): void;
  /** Call these around a drag, so the host records one gesture. */
  sliderDragStarted(): void;
  sliderDragEnded(): void;
}

/** Mirrors a juce::WebToggleButtonRelay: a bool parameter. */
export interface ToggleState {
  readonly name: string;
  readonly properties: { name: string; parameterIndex: number };
  readonly valueChangedEvent: ListenerList;
  readonly propertiesChangedEvent: ListenerList;
  getValue(): boolean;
  setValue(value: boolean): void;
}

/** Mirrors a juce::WebComboBoxRelay: a choice parameter. */
export interface ComboBoxState {
  readonly name: string;
  readonly properties: { name: string; parameterIndex: number; choices: string[] };
  readonly valueChangedEvent: ListenerList;
  readonly propertiesChangedEvent: ListenerList;
  getChoiceIndex(): number;
  setChoiceIndex(index: number): void;
}

/** Calls a function registered with WebBrowserComponent::Options::withNativeFunction. */
export function getNativeFunction<Result = unknown>(
  name: string,
): (...args: unknown[]) => Promise<Result>;

export function getSliderState(name: string): SliderState;
export function getToggleState(name: string): ToggleState;
export function getComboBoxState(name: string): ComboBoxState;

/** An address the backend's ResourceProvider answers, on every platform. */
export function getBackendResourceAddress(path: string): string;

export class ControlParameterIndexUpdater {
  constructor(controlParameterIndexAnnotation: string);
  handleMouseMove(event: MouseEvent): void;
}

/** Returned by addEventListener; pass it to removeEventListener. */
export type EventListenerHandle = [string, number];

declare global {
  interface Window {
    __JUCE__: {
      backend: {
        /** Listens for juce::WebBrowserComponent::emitEventIfBrowserIsVisible. */
        addEventListener(eventId: string, fn: (payload: unknown) => void): EventListenerHandle;
        removeEventListener(handle: EventListenerHandle): void;
        emitEvent(eventId: string, payload: unknown): void;
      };
      initialisationData: {
        __juce__platform: string[];
        __juce__functions: string[];
        __juce__sliders: string[];
        __juce__toggles: string[];
        __juce__comboBoxes: string[];
      };
    };
  }
}
