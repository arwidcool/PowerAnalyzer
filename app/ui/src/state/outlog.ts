// When the output was off, for the head of a recording and its CSV. The figures stay as measured (owner, 12-23). The unit
// is only asked now and then, so a time counts as off
// from the last answer that said on to a little after the first one that says on again.
// Pure, tests/outlog.test.mjs.
export type Off = [number, number][];

/** Samples of the moment of an answer may still be on their way, seconds. */
const LATE = 0.3;
const MOST = 200;

export class OutLog {
  private off: Off = []; private open: number | null = null; private on = NaN; private unit: unknown = undefined;
  /** An answer of the unit: on, off or none. `t`: time of the newest sample. `unit`: another one starts anew, its time does too. */
  seen(on: boolean | null, t: number, unit: unknown) {
    if (unit !== this.unit) { this.unit = unit; this.off = []; this.open = null; this.on = NaN; }
    if (on === null) return;
    if (!on) { this.open ??= isNaN(this.on) ? -Infinity : this.on; return; }
    if (this.open !== null) { this.off.push([this.open, t + LATE]); this.open = null; }
    this.on = t;
  }
  /** The times off between two times, counted from the first. Undefined: the unit has not said. */
  spans(t0: number, t1: number): Off | undefined {
    if (this.open === null && isNaN(this.on)) return undefined;
    return cutOff(this.open === null ? this.off : [...this.off, [this.open, Infinity]], t0, t1);
  }
}
export const outLog = new OutLog();

/** The part of a list from t0 to t1, counted from t0. */
export function cutOff(l: Off, t0: number, t1: number): Off {
  let o: Off = [];
  for (const [a, b] of l) {
    if (b <= t0 || a >= t1) continue;
    const p: [number, number] = [Math.max(0, a - t0), Math.min(b, t1) - t0], last = o[o.length - 1];
    if (last && p[0] <= last[1]) last[1] = Math.max(last[1], p[1]); else o.push(p);
  }
  // Too many for a header: neighbours become one, never fewer seconds off.
  while (o.length > MOST) o = o.flatMap((p, i) => (i % 2 ? [] : [[p[0], (o[i + 1] ?? p)[1]] as [number, number]]));
  return o;
}
/** What a file holds, checked. Null: it does not say. */
export function readOff(v: unknown): Off | null {
  if (!Array.isArray(v)) return null;
  return v.filter(p => Array.isArray(p) && p.length === 2 && p.every(x => typeof x === 'number' && isFinite(x)) && p[1] > p[0]).sort((a, b) => a[0] - b[0]) as Off;
}
export const offText = (l: Off | null, seconds: number) => (!l ? '-' : !l.length ? 'On' : l[0][0] <= 0 && l[0][1] >= seconds - 1e-5 ? 'Off' : 'Off in part');
