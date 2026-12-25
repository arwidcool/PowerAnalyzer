// How long the big figures average: the named steps, and the mean itself. Pure, tests/readavg.test.mjs.
// The figures come from the live rows, each the mean of 40 raw samples, so the shortest honest time is one row.

/** Shortest and longest averaging time, seconds. */
export const READ_MIN = 1e-4, READ_MAX = 1;
export const READ_DEF = 0.1;
export interface ReadStep { s: number; name: string; time: string }
export const READ_STEPS: ReadStep[] = [
  { s: 1e-4, name: 'Fastest', time: '100 µs' },
  { s: 0.01, name: 'Fast', time: '10 ms' },
  { s: 0.1, name: 'Normal', time: '100 ms' },
  { s: 0.5, name: 'Slow', time: '500 ms' },
  { s: 1, name: 'Slowest', time: '1 s' },
];
export const clampRead = (s: number) => Math.min(READ_MAX, Math.max(READ_MIN, s));
/** The step of a time, undefined for a time set in an older version that is not a step. */
export const stepOf = (s: number) => READ_STEPS.find(x => Math.abs(x.s - s) < x.s * 1e-6);
export const readTime = (s: number) => stepOf(s)?.time ?? (s < 1e-3 ? `${+(s * 1e6).toPrecision(3)} µs` : `${+(s * 1e3).toPrecision(3)} ms`);

/** Rows in a circle: `head` is the next slot, `count` rows are held. `n` is the valid samples behind a row. */
export interface Rows { t: ArrayLike<number>; a: ArrayLike<number>; v: ArrayLike<number>; p: ArrayLike<number>; n: ArrayLike<number>; gaps: ArrayLike<number>; head: number; count: number }

/** Mean of every valid sample in the last `span` (in row time units) up to the row at `last`. */
export function meanOfLast(r: Rows, last: number, span: number) {
  const size = r.t.length, from = r.t[last] - span;
  let a = 0, v = 0, p = 0, n = 0;
  for (let k = 0; k < r.count; k++) {
    const i = (r.head + size - 1 - k) % size;
    if (n && r.t[i] <= from) break;
    const w = r.n[i]; if (r.gaps[i] || !(w > 0)) continue;
    a += r.a[i] * w; v += r.v[i] * w; p += r.p[i] * w; n += w;
  }
  return { amps: a / n, volts: v / n, watts: p / n, n };
}

/** The same for the voltage alone. A row with `gaps` below 0 misses only the current: its voltage counts. */
export function voltsOfLast(r: Rows, last: number, span: number) {
  const size = r.t.length, from = r.t[last] - span;
  let v = 0, n = 0;
  for (let k = 0; k < r.count; k++) {
    const i = (r.head + size - 1 - k) % size;
    if (n && r.t[i] <= from) break;
    const w = r.gaps[i] < 0 ? r.n[i] || -r.gaps[i] : r.gaps[i] ? 0 : r.n[i]; if (!(w > 0)) continue;
    v += r.v[i] * w; n += w;
  }
  return v / n;
}
