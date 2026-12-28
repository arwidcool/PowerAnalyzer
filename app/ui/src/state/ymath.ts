// Y scale maths: typed limits, round limits to start from, and max hold. No app state: this runs in the node tests.
import { numIn } from '../shell/format.ts';
import { PREFIX, pow10 } from '../shell/axisLabels.ts';

export type YMode = 'fit' | 'fixed' | 'max';
export type Range = [number, number];
export interface YTrack { mode: YMode; lo: number | null; hi: number | null }

/** Closest current scale (owner 12-22): 10 nA per division, 5 divisions, and no log axis below 10 nA. Under it there is only noise. */
export const I_DIV = 1e-8, I_SPAN = 5 * I_DIV;
export function atLeast([lo, hi]: Range, log: boolean): Range {
  if (log) return [Math.max(lo, I_DIV), Math.max(hi, 10 * I_DIV)];
  const add = (I_SPAN - (hi - lo)) / 2;
  return add > 0 ? [lo - add, hi + add] : [lo, hi];
}

const clean = (v: number) => +v.toPrecision(12);

/** A limit as the field shows it: "200 mA", "0 A". It reads back as the same value. */
export function limitText(v: number, unit: string): string {
  const a = Math.abs(v), [m, p] = a === 0 ? PREFIX[0] : PREFIX.find(([k]) => a >= k * (1 - 1e-9)) ?? PREFIX[PREFIX.length - 1];
  return `${clean(v / m)} ${p}${unit}`;
}
/** A typed limit in the base unit, NaN when it is no value. A bare number takes the prefix the field had (`was`). */
export function parseLimit(t: string, unit: string, was = unit): number {
  const p = was.length > unit.length ? was[0] : '';
  const k = { m: 1e-3, 'µ': 1e-6, n: 1e-9 }[p as 'm'] ?? 1;
  return clean(numIn(t.replace(/\u03bc/g, 'µ').replace(/\u2212/g, '-'), k === 1 ? unit : p + unit) * k);
}

export type Limits = { lo: number; hi: number } | { err: string; at: 'lo' | 'hi' | 'both' };
/** Both limits together: the values, or why they are refused. */
export function checkLimits(lo: number, hi: number, log: boolean, current = false): Limits {
  if (!isFinite(lo)) return { err: 'Low is not a value.', at: 'lo' };
  if (!isFinite(hi)) return { err: 'High is not a value.', at: 'hi' };
  if (log && hi <= 0) return { err: 'A log axis needs limits above 0.', at: 'both' };
  if (log && lo <= 0) return { err: 'A log axis needs a low above 0.', at: 'lo' };
  if (lo >= hi) return { err: 'Low must be below high.', at: 'both' };
  if (current && log && lo < I_DIV * 0.999) return { err: 'Lowest is 10 nA.', at: 'lo' };
  if (current && !log && hi - lo < I_SPAN * 0.999) return { err: 'Limits need 50 nA between them.', at: 'both' };
  if (hi - lo < 1e-9 * Math.max(Math.abs(lo), Math.abs(hi))) return { err: 'Limits are too close.', at: 'both' };
  return { lo, hi };
}

/** Round limits just outside a shown range: the start of Fixed. */
export function roundLimits(r: Range, log: boolean): Range {
  const st = (v: number, down: number) => pow10(Math.floor(Math.log10(Math.abs(v)) + 1e-9) - down);
  if (log && r[0] > 0) { const a = st(r[0], 0), b = st(r[1], 0); return [clean(Math.floor(r[0] / a + 1e-9) * a), clean(Math.ceil(r[1] / b - 1e-9) * b)]; }
  const s = st(r[1] - r[0], 1);
  return [clean(Math.floor(r[0] / s + 1e-9) * s), clean(Math.ceil(r[1] / s - 1e-9) * s)];
}

/** Max hold: the held range grown by what is wanted now, never smaller. */
export const grow = (held: Range | undefined, want: Range): Range => (held ? [Math.min(held[0], want[0]), Math.max(held[1], want[1])] : [want[0], want[1]]);

/** Runs of columns outside the limits, [first, last, side]: 1 above, -1 below. Runs closer than `join` are one mark. */
export function outside(mn: ArrayLike<number>, mx: ArrayLike<number>, n: number, lo: number, hi: number, join = 10): [number, number, 1 | -1][] {
  const out: [number, number, 1 | -1][] = [];
  for (const side of [1, -1] as const) {
    let a = -1, b = -1;
    for (let c = 0; c < n; c++) {
      if (!(side > 0 ? mx[c] > hi : mn[c] < lo)) continue;
      if (a >= 0 && c - b > join) { out.push([a, b, side]); a = -1; }
      if (a < 0) a = c;
      b = c;
    }
    if (a >= 0) out.push([a, b, side]);
  }
  return out;
}

/** The Y scale button is lit while something is set: fixed limits or max hold on any track. */
export const yLit = (s: Record<string, { mode: YMode }>) => Object.values(s).some(t => t.mode !== 'fit');
