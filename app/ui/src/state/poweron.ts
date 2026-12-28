// Where the output came on in a recording: t = 0 of a recording from power-on. Pure, tests/poweron.test.mjs.

/** First row at which the voltage has risen from below the level to it or above, -1 when it did not rise.
 *  The level is a tenth of the set voltage, 50 mV at least. Rows with no reading are passed over. */
export function edgeRow(v: ArrayLike<number>, n: number, setV: number | null): number {
  const level = Math.max(0.05, 0.1 * (setV ?? 0));
  let low = false;
  for (let i = 0; i < n; i++) {
    const x = v[i];
    if (!(x === x)) continue;
    if (x < level) low = true; else if (low) return i;
  }
  return -1;
}

/** The header's figure for a part that starts `by` seconds later: undefined when the edge is before it. */
export const powerAfter = (powerOn: number | undefined, by: number) => (powerOn !== undefined && powerOn - by >= -1e-9 ? Math.max(0, powerOn - by) : undefined);
