// Switchings of the output relay and the discharge relay, marked in the plot. The unit tells the moment it switches the coil, to
// the sample; the contact follows some ms later. Pure, tests/relays.test.mjs.
/** Time, state from then on, what changed: OUT, DIS. */
export type Relays = [number, number, number][];
export const OUT = 1, DIS = 2;
export const RELAY_NAME = 'Relays', RELAY_WHY = 'The unit switches its output or discharge relay.';

const SPS = 400_000, MOST = 2000;

/** Three numbers each from the engine, put behind the list. */
export function addRelays(l: Relays, s: ArrayLike<number>, shift = 0) {
  for (let i = 0; i + 2 < s.length; i += 3) l.push([s[i] / SPS + shift, s[i + 1], s[i + 2]]);
  if (l.length > MOST) l.splice(0, l.length - MOST);
}
/** The part from t0 to t1, counted from `from`. */
export const cutRelays = (l: Relays, t0: number, t1: number, from = t0): Relays => l.filter(r => r[0] >= t0 && r[0] <= t1).map(r => [r[0] - from, r[1], r[2]]);
/** What a file holds, checked. */
export const readRelays = (v: unknown): Relays => (Array.isArray(v) ? v.filter(p => Array.isArray(p) && p.length === 3 && p.every(x => typeof x === 'number' && isFinite(x))) as Relays : []);
/** What a mark says. */
export const relayText = (r: Relays[number]) => [...(r[2] & OUT ? [`Relay ${r[1] & OUT ? 'on' : 'off'}`] : []), ...(r[2] & DIS ? [`Discharge ${r[1] & DIS ? 'on' : 'off'}`] : [])].join(', ');
/** Where each mark stands, for marks at x (px, in order) with names w wide: what there is room for, 2 line and name, 1 line, 0 a tick at the
 *  top, and the row of its name. Marks nearer than a name are a group: up to 3 names stand under each other, more have none.
 *  Only the distances count, so nothing moves while the plot scrolls: give it all marks, not only those in view. */
export function relayRoom(x: number[], w: number[]): { room: (0 | 1 | 2)[]; row: number[] } {
  const room: (0 | 1 | 2)[] = [], row: number[] = [];
  for (let i = 0, j; i < x.length; i = j) {
    let end = x[i] + w[i];
    for (j = i + 1; j < x.length && x[j] < end; j++) end = Math.max(end, x[j] + w[j]);
    const n = j - i, tight = n > 3 && (x[j - 1] - x[i]) / (n - 1) < 8;
    for (let q = i; q < j; q++) { room.push(n <= 3 ? 2 : tight ? 0 : 1); row.push(q - i); }
  }
  return { room, row };
}
/** The live plot's. */
export const liveRelays: Relays = [];
