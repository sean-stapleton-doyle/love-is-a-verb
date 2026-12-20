import './style.css'
import { bindMeter } from './meter'
import { bindParameters, defaultFormat, hasBackend } from './params'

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

  await bindParameters(document, {
    format: {
      // The lowest gain is silence (see Source/Parameters.h).
      gain: (value, info) => (value <= info.min ? '-inf dB' : defaultFormat(value, info)),
    },
  })
}

start().catch((error: unknown) => {
  console.error(error)
})
