// The tape echo's heads and speeds, as Source/algorithms/TapeEchoes.h sets
// them (docs/tape-echo.md, "Speeds and heads"), for the graph and the Sync menus.

// The tape echo, as in tapeEcho (Source/algorithms/TapeEchoes.h) and headChoices
// (Source/dsp/TapeEcho.h): each head's delay at the fastest speed, in
// seconds; the slowest speed takes head 1 to 177 ms.
export const tapeHeadDelays = [0.069, 0.131, 0.189] as const
/** The fastest tape speed over the slowest. */
export const tapeSpeedRange = 0.4 / 0.156
/** The heads each Heads choice plays, by index, and the choice's name. */
export const tapeHeadChoices: readonly (readonly [string, readonly number[]])[] = [
  ['1', [0]], ['2', [1]], ['3', [2]], ['1+2', [0, 1]], ['2+3', [1, 2]], ['1+3', [0, 2]], ['1+2+3', [0, 1, 2]],
]

/** A head's delay at a Repeat rate: the speed is v_min (v_max / v_min)^rate (docs/tape-echo.md, "Speeds and heads"). */
export function headDelay(head: number, repeatRate: number): number {
  const rate = Math.min(1, Math.max(0, repeatRate))
  return (tapeHeadDelays[head] ?? 0) * tapeSpeedRange ** (1 - rate)
}
