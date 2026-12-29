// The samples of a picked rate as the rows of a recording: each row holds the lowest and highest of the samples that start
// in it, none where none starts. The pyramid then gives their columns at any zoom. Pure.
import type { Rows } from './pyramid';

/** Empty rows with the times of `r`. */
export function rateRows(r: Rows): Rows {
  const n = r.n, f = () => new Float64Array(n), u = () => new Uint32Array(n);
  return { n, t: r.t.subarray(0, n), a: f(), amin: f() as never, amax: f() as never, v: f(), vmin: f() as never, vmax: f() as never, p: f(), pmin: f(), pmax: f(),
    lostN: u(), skipN: u(), unmeasN: u(), fillA: f(), fillP: f(), cnt: f(), gapN: f(), gaps: new Uint8Array(n), range: new Int8Array(n).fill(-1) };
}
function put(o: Rows, i: number, amps: [number, number] | null, volts: [number, number], watts: [number, number] | null) {
  const first = !o.cnt[i] && o.gaps[i] !== 3;
  const mm = (lo: { [i: number]: number }, hi: { [i: number]: number }, v: [number, number], fresh: boolean) => { if (fresh || v[0] < lo[i]) lo[i] = v[0]; if (fresh || v[1] > hi[i]) hi[i] = v[1]; };
  mm(o.vmin, o.vmax, volts, first);
  // 3: only the voltage, as the pyramid knows it.
  if (!amps || !watts) { if (!o.cnt[i]) o.gaps[i] = 3; return; }
  mm(o.amin, o.amax, amps, !o.cnt[i]); mm(o.pmin, o.pmax, watts, !o.cnt[i]);
  o.cnt[i] = 1; o.gaps[i] = 0;
}
/** One engine row, the point of one block of the rate. */
export function addPoint(o: Rows, i: number, b: Float64Array, at: number) {
  if (b[at + 12] > 0) put(o, i, [b[at + 1], b[at + 1]], [b[at + 4], b[at + 4]], [b[at + 9], b[at + 9]]);
  else if (b[at + 7] < 0 || (b[at + 7] > 0 && (b[at + 5] || b[at + 6]))) put(o, i, null, [b[at + 4], b[at + 4]], null);
}
/** The means of blocks of `per` samples made from whole rows, weighted by their samples, on the grid of the recording's own
 *  time. Each stands in the first row of its block. */
export function fromRows(r: Rows & { rate?: number; shift?: number }, per: number, sps = 400_000): Rows {
  const out = rateRows(r), shift = r.shift ?? 0;
  let block = NaN, at = 0, k = 0, v = 0, vk = 0, a = 0, p = 0;
  const end = () => { if (k > 0) put(out, at, [a / k, a / k], [v / vk, v / vk], [p / k, p / k]); else if (vk > 0) put(out, at, null, [v / vk, v / vk], null); k = v = vk = a = p = 0; };
  for (let i = 0; i < r.n; i++) {
    const b = Math.floor((r.t[i] - shift) * sps / per + 1e-6);
    if (b !== block) { end(); block = b; at = i; }
    const n = r.cnt[i];
    if (n > 0) { a += r.a[i] * n; p += r.p[i] * n; k += n; v += r.v[i] * n; vk += n; }
    else if (r.gaps[i] === 3) { v += r.v[i]; vk++; }
  }
  end();
  return out;
}
