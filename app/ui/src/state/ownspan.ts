// Starts of the output: the unit's own capacitor charges to the set voltage, first behind the open relay, then with the device
// on it. The plot marks them, never the zero checks behind the open relay (owner 12-26). Pure, tests/ownspan.test.mjs.
export type Own = [number, number][];
export const OWN_NAME = 'Internal capacitor', OWN_WHY = 'The unit charges its own capacitor.';

const SPS = 400_000, MOST = 2000;
/** A time that goes on comes in pieces: ones nearer than this are one. */
const JOIN = 10 / SPS;

/** Pieces from the engine, first and last sample of each, put behind the list. */
export function addOwn(l: Own, s: ArrayLike<number>, shift = 0) {
  for (let i = 0; i + 1 < s.length; i += 2) {
    const a = s[i] / SPS + shift, b = (s[i + 1] + 1) / SPS + shift, e = l[l.length - 1];
    if (e && a <= e[1] + JOIN && a >= e[0]) e[1] = Math.max(e[1], b); else l.push([a, b]);
  }
  if (l.length > MOST) l.splice(0, l.length - MOST);
}
/** The part from t0 to t1, counted from `from`. */
export const cutOwn = (l: Own, t0: number, t1: number, from = t0): Own =>
  l.filter(([a, b]) => b > t0 && a < t1).map(([a, b]) => [Math.max(a, t0) - from, Math.min(b, t1) - from]);
/** What a file holds, checked. */
export const readOwn = (v: unknown): Own => (Array.isArray(v) ? v.filter(p => Array.isArray(p) && p.length === 2 && p.every(x => typeof x === 'number' && isFinite(x)) && p[1] > p[0]) as Own : []);
/** The live plot's. */
export const liveOwn: Own = [];
