// showAlgorithm on its own: which [data-algorithms] marks show for an algorithm.

import { describe, expect, test } from 'vitest'
import { algorithmsOf, families, groupByFamily, showAlgorithm } from '../src/algorithms'

describe('showAlgorithm', () => {
  test('shows what lists the algorithm, hides what doesn\'t, and leaves unmarked elements alone', () => {
    document.body.innerHTML = `
      <div id="plate" data-algorithms="plate"></div>
      <div id="both" data-algorithms="plate  moorer"></div>
      <div id="moorer" data-algorithms="moorer"></div>
      <div id="all"></div>`
    showAlgorithm(document, 'moorer')
    const hidden = (id: string) => document.getElementById(id)?.hidden
    expect(hidden('plate')).toBe(true)
    expect(hidden('both')).toBe(false)
    expect(hidden('moorer')).toBe(false)
    expect(hidden('all')).toBe(false)
  })

  test('sets data-algorithm on the elements that carry one', () => {
    document.body.innerHTML = `<div id="stage" data-algorithm="plate"></div><div id="other"></div>`
    showAlgorithm(document, 'gerzon')
    expect(document.getElementById('stage')?.dataset.algorithm).toBe('gerzon')
    expect(document.getElementById('other')?.dataset.algorithm).toBeUndefined()
  })

  test('reads a mark\'s names, ignoring extra spaces', () => {
    const element = document.createElement('div')
    element.dataset.algorithms = ' plate  moorer '
    expect(algorithmsOf(element)).toEqual(['plate', 'moorer'])
  })
})

describe('the menu', () => {
  const menuOf = (names: string[]) => {
    const menu = document.createElement('select')
    menu.append(...names.map((name, index) => {
      const option = document.createElement('option')
      option.value = String(index)
      option.textContent = name
      return option
    }))
    return menu
  }

  test('groups every algorithm once and keeps what is chosen', () => {
    const names = ['Plate', 'Moorer', 'FDN', 'Gerzon', 'Tape echo', 'Expanse', 'Ambient', 'Spectral', 'Resonator']
    const menu = menuOf(names)
    menu.value = '6'
    groupByFamily(menu)
    expect([...menu.querySelectorAll('optgroup')].map((g) => [g.label, [...g.querySelectorAll('option')].map((o) => o.text)])).toEqual(families)
    expect([...menu.options].map((o) => o.text).sort()).toEqual([...names].sort())
    expect(menu.value).toBe('6')
  })

  test('keeps an algorithm that has no family', () => {
    const menu = menuOf(['Plate', 'New'])
    groupByFamily(menu)
    expect([...menu.options].map((o) => [o.text, o.value])).toEqual([['Plate', '0'], ['New', '1']])
  })
})
