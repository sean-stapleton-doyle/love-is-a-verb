// In a plain browser (no plugin), the page says its controls aren't connected.

import { expect, test } from 'vitest'
import { loadPage, settle } from './page'

test('without the plugin, the page shows the "not connected" notice', async () => {
  loadPage()
  await import('../src/main')
  await settle()
  expect(document.body.classList.contains('no-backend')).toBe(true)
})
