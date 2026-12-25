// Every pulse of the view as a row, sorted by any column, and as CSV. Pure, tests/pulselist.test.mjs.
import type { Pulse, PulseRows } from './pulses.ts';

export type PCol = 'n' | 'start' | 'type' | 'len' | 'peak' | 'mean' | 'q' | 'rest' | 'lost';
export interface PRow { p: Pulse; n: number; start: number; type: string; len: number; peak: number; mean: number; q: number;
  /** Time since the end of the pulse before. NaN: none before it, or samples lost between. */
  rest: number; lost: number }

export function pulseRows(pulses: Pulse[], rows: PulseRows, names: string[], origin: number, sps: number): PRow[] {
  return pulses.map((p, k) => {
    const b = pulses[k - 1];
    let rest = b ? p.t0 - b.t1 : NaN;
    if (b) for (let i = b.i1; i <= p.i0; i++) if (rows.gap[i] > 0) { rest = NaN; break; }
    let n = 0; for (let i = p.i0; i <= p.i1; i++) n += rows.cov ? rows.cov(i) : rows.cnt[i];
    return { p, n: k + 1, start: p.t0 - origin, type: p.cut ? 'Cut' : names[p.group] ?? '', len: p.len, peak: p.peak, mean: n > 0 ? p.q / (n / sps) : NaN, q: p.q, rest, lost: p.lost };
  });
}
/** Sorted copy, up or down. No value goes last either way, equal ones stay in time order. */
export function sortRows(r: PRow[], by: PCol, down: boolean): PRow[] {
  const s = down ? -1 : 1;
  const names = by === 'type' ? [...new Set(r.map(x => x.type))].sort((a, b) => a.localeCompare(b, 'en', { numeric: true })) : [], place = new Map(names.map((n, i) => [n, i]));
  const key = new Float64Array(r.length), idx = new Uint32Array(r.length);
  for (let i = 0; i < r.length; i++) { const v = by === 'type' ? place.get(r[i].type)! : r[i][by]; key[i] = isNaN(v) ? Infinity : v * s; idx[i] = i; }
  idx.sort((a, b) => (key[a] < key[b] ? -1 : key[a] > key[b] ? 1 : r[a].n - r[b].n));
  return Array.from(idx, i => r[i]);
}
const cell = (t: string) => (/[",\n]/.test(t) ? `"${t.replace(/"/g, '""')}"` : t);
export function pulseCsv(r: PRow[]): string {
  const f = (x: number, d = 9) => (isFinite(x) ? String(+x.toPrecision(d)) : '');
  return ['Number,Start s,Type,Length s,Peak A,Mean A,Charge C,Rest before s,Lost samples',
    ...r.map(x => [x.n, f(x.start, 12), cell(x.type), f(x.len), f(x.peak), f(x.mean), f(x.q), f(x.rest), x.lost].join(','))].join('\n') + '\n';
}
