// The output meter. The editor sends {left, right} peaks (linear, 0..1 and
// above) as a "meter" event about 30 times a second; see
// PluginEditor::timerCallback.

interface Peaks {
  left: number
  right: number
}

const floorDb = -60

/** A peak as a 0..1 bar length on a -60..0 dB scale. */
export function barLength(peak: number): number {
  if (peak <= 0) return 0
  const db = 20 * Math.log10(peak)
  return Math.min(1, Math.max(0, (db - floorDb) / -floorDb))
}

/** Drives the elements' --level custom property from the meter events. */
export function bindMeter(left: HTMLElement, right: HTMLElement): void {
  // Each bar jumps up to a new peak and falls back slowly, as meters do.
  const fall = 0.04
  let shown = { left: 0, right: 0 }

  window.__JUCE__.backend.addEventListener('meter', (payload) => {
    const peaks = payload as Peaks
    shown = {
      left: Math.max(barLength(peaks.left), shown.left - fall),
      right: Math.max(barLength(peaks.right), shown.right - fall),
    }
    left.style.setProperty('--level', String(shown.left))
    right.style.setProperty('--level', String(shown.right))
  })
}
