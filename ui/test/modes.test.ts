// showMode on its own: which [data-modes] marks show for a mode.

import { describe, expect, test } from 'vitest'
import { modesOf, showMode } from '../src/modes'

describe('showMode', () => {
  test('shows what lists the mode, hides what doesn\'t, and leaves unmarked elements alone', () => {
    document.body.innerHTML = `
      <div id="plate" data-modes="plate"></div>
      <div id="both" data-modes="plate  moorer"></div>
      <div id="moorer" data-modes="moorer"></div>
      <div id="all"></div>`
    showMode(document, 'moorer')
    const hidden = (id: string) => document.getElementById(id)?.hidden
    expect(hidden('plate')).toBe(true)
    expect(hidden('both')).toBe(false)
    expect(hidden('moorer')).toBe(false)
    expect(hidden('all')).toBe(false)
  })

  test('sets data-mode on the elements that carry one', () => {
    document.body.innerHTML = `<div id="stage" data-mode="plate"></div><div id="other"></div>`
    showMode(document, 'gerzon')
    expect(document.getElementById('stage')?.dataset.mode).toBe('gerzon')
    expect(document.getElementById('other')?.dataset.mode).toBeUndefined()
  })

  test('reads a mark\'s names, ignoring extra spaces', () => {
    const element = document.createElement('div')
    element.dataset.modes = ' plate  moorer '
    expect(modesOf(element)).toEqual(['plate', 'moorer'])
  })
})
