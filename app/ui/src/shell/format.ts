// Number formats, the same as the approved mockup (mockups/pc-app/app/app.js eng, fmtT).

/** Engineering format with a unit: eng(4.21e-6, 'A', 3) -> "4.21 µA". Not a number -> "-". */
export function eng(v: number, u: string, d = 4, range = -1): string {
  const [n, p] = rangeParts(v, u, range) ?? engParts(v, u, d);
  return p ? `${n} ${p}` : n;
}

/** "-0.0" is 0.0. */
const noMinus = (n: string) => (n[0] === '-' && !/[1-9]/.test(n) ? n.slice(1) : n);
/** A current or power as the unit's display writes it (firmware display/PanelText.cpp ranged(); owner 12-25: both show the same, 10 a
 *  second). LOW: 5 nA steps (owner 12-30), nA under 1 µA, else µA. MID: 0.1 µA steps, µA under 1 mA, else mA with 4 decimals. HIGH: 10 µA steps, µA
 *  under 1 mA, else mA with 2. From 1 A on A with 4. With a minus at most five digits. A power: 1 µW in MID, 10 µW in HIGH. `to`: the unit picked in Settings, with the
 *  same last digit. Null for a power in LOW and when the range is not known. Only how it is written: nothing calculated goes through here. */
const LAST: Record<string, number[]> = { A: [-9, -7, -5], W: [-6, -6, -5] };
export function rangeParts(v: number, u: string, range: number, to = ''): [string, string] | null {
  if (!(range >= 0 && range <= 2) || (u !== 'A' && u !== 'W') || (range === 0 && u === 'W') || !isFinite(v)) return null;
  // -9 is LOW under 1 mA: whole nA, to the nearest 5
  const at = (last: number) => { const s = last === -9 ? 5 : 1; return s * Math.round(+(Math.abs(v) * 10 ** -last / s).toPrecision(14)); };
  let last = LAST[u][range];
  if (!range && (at(last) >= 1e6 || (v < 0 && at(-8) >= 1e5))) last = -6; // 1 mA
  const under = (e: number) => at(last) < 10 ** (e - last);
  if (!under(0)) last = -4;
  if (v < 0 && at(last) >= 1e5) last++; // room for the minus: five digits
  const k = !under(0) ? '' : !under(-3) ? 'm' : range || !under(-6) ? 'µ' : 'n';
  const unit = to || k + u, e = ({ m: -3, 'µ': -6, n: -9 } as Record<string, number>)[unit.slice(0, -1)] ?? 0;
  return [noMinus((v < 0 ? '-' : '') + (at(last) * 10 ** (last - e)).toFixed(Math.max(0, e - last))), unit];
}

/** The number and the prefixed unit apart, for the big readouts: [ "4.21", "µA" ]. */
export function engParts(v: number, u: string, d = 4): [string, string] {
  if (!isFinite(v)) return ['-', ''];
  const a = Math.abs(v), pre: [number, string][] = [[1, ''], [1e-3, 'm'], [1e-6, 'µ'], [1e-9, 'n']];
  let s = 1, p = '';
  for (const [k, pp] of pre) { if (a >= k * 0.9995 || k === 1e-9) { s = k; p = pp; break; } }
  if (a === 0) { s = 1; p = ''; }
  const x = v / s, dig = Math.max(0, d - String(Math.floor(Math.abs(x))).length);
  return [noMinus(x.toFixed(dig)), `${p}${u}`];
}

/** Last digit of a current (owner 12-30): 5 nA in LOW for means shorter than 1 s, 10 nA with MID or HIGH fixed (`range` 1, 2), 1 nA from 1 s.
 *  Below that it is noise. Exports keep every digit. */
export const currentStep = (secs: number, range = -1) => (secs >= 0.999 ? 1e-9 : range > 0 ? 1e-8 : 5e-9);
export function ampParts(v: number, secs: number, d = 3, range = -1): [string, string] {
  if (!isFinite(v)) return ['-', ''];
  const st = currentStep(secs, range), q = Math.round(v / st) * st;
  if (Math.abs(q) < st / 2) return ['0', 'nA'];
  const [n, p] = engParts(q, 'A', d), max = Math.max(0, Math.ceil(Math.log10({ A: 1, mA: 1e-3, 'µA': 1e-6, nA: 1e-9 }[p]! / st) - 1e-9));
  const has = (n.split('.')[1] ?? '').length;
  // fewer places than the step needs: rounded once, from the value itself
  const once = has < max ? engParts(v, 'A', d) : null;
  return once?.[1] === p ? once : [has > max ? Number(n).toFixed(max) : n, p];
}
/** The same figure in a unit that does not change ("mA"), or the best one when `to` is empty. It keeps the last digit
 *  the best unit would show: 4.21 µA is 0.00421 mA, never a rounded 0. */
export function partsIn(v: number, u: string, to: string, d = 4, secs?: number): [string, string] {
  const [n, p] = secs === undefined ? engParts(v, u, d) : ampParts(v, secs, d);
  if (!to || !p || p === to) return [n, p];
  if (n === '0') return [n, to];
  const e = (x: string) => ({ m: -3, 'µ': -6, n: -9 }[x.slice(0, -1)] ?? 0), dec = e(to) - e(p) + (n.split('.')[1] ?? '').length;
  // a current: on the step where that is shown, else rounded once
  const q = secs === undefined || 10 ** (e(to) - Math.max(0, dec)) > 1.5 * currentStep(secs) ? v : Math.round(v / currentStep(secs)) * currentStep(secs);
  return [(q * 10 ** -e(to)).toFixed(Math.max(0, dec)), to];
}
export const ampText = (v: number, secs: number, d = 3, range = -1) => ampParts(v, secs, d, range).join(' ').trim();

export const fmtT = (t: number) => (Math.abs(t) < 1e-3 ? `${(t * 1e6).toFixed(0)} µs` : Math.abs(t) < 1 ? `${+(t * 1e3).toFixed(1)} ms` : `${+t.toFixed(3)} s`);

/** A number as typed, "3.3" or "3,3", or NaN: text with anything else in it is not a number. */
export const num = (t: string) => (t.trim() === '' ? NaN : Number(t.replace(',', '.')));

const PFX: Record<string, number> = { p: -12, n: -9, u: -6, 'µ': -6, m: -3, '': 0, k: 3, M: 6 };
/** A value typed into a field shown in `unit` ("mA", "V", "µA"), in that unit. Takes "3.3", "3,3", SI prefixes and the
 *  unit ("500u", "0.5 A", "4k7", "40mA"). A bare number is in the field's unit. NaN when it is not a value. */
export function numIn(t: string, unit: string): number {
  const m0 = /^([pnuµmkM]?)(A|V|W|s|Ω)$/.exec(unit);
  if (!m0) return num(t);
  const base = m0[2], fp = PFX[m0[1]];
  const m = new RegExp(`^\\s*([+-]?(?:\\d+[.,]?\\d*|[.,]\\d+)(?:e[+-]?\\d+)?)\\s*([pnuµmkM]?)(\\d*)\\s*(${base})?\\s*$`).exec(t);
  if (!m) return NaN;
  const [, n, p, tail, b] = m;
  if (tail && !p) return NaN;                                     // "1 000" is not 1
  if (!p && !b) return num(n);
  if (tail && /[.,e]/i.test(n)) return NaN;                       // "4.7k7" is not a value
  const v = num(tail ? `${n}.${tail}` : n);
  return v * Math.pow(10, PFX[p] - fp);
}

/** A whole number as typed into a field shown in `unit`: "115200", "1.5M", "400 kHz". NaN when it is not one. */
export function wholeIn(t: string, unit: string): number {
  const s = t.trim().toLowerCase(), u = unit.toLowerCase(), m = /^(\d+(?:\.\d+)?)\s*([km]?)$/.exec(s.endsWith(u) ? s.slice(0, s.length - u.length).trim() : s);
  return m ? Math.round(+m[1] * (m[2] === 'k' ? 1e3 : m[2] === 'm' ? 1e6 : 1)) : NaN;
}

/** Seconds as hh:mm:ss. */
/** A count with its thousands apart, "-" when not known. */
export const count = (n: number | undefined) => (n !== undefined && isFinite(n) ? n.toLocaleString('en') : '-');
export const hms = (s: number) => [s / 3600, (s / 60) % 60, s % 60].map(x => String(Math.floor(x)).padStart(2, '0')).join(':');

/** A time span for labels: 0.35 -> "350 ms", 90 -> "1.5 min", 7200 -> "2 h". */
export function span(s: number): string {
  const r = (x: number) => String(+x.toPrecision(3));
  if (s < 1) return `${r(s * 1e3)} ms`;
  if (s < 60) return `${r(s)} s`;
  if (s < 3600) return `${r(s / 60)} min`;
  return `${r(s / 3600)} h`;
}

/** A typed span: "350 ms", "45", "45s", "3 min", "2h", "1:30" (min:s). Seconds, or NaN. */
export function parseSpan(txt: string): number {
  const t = txt.trim().toLowerCase().replace(',', '.');
  const c = t.match(/^(\d+):(\d{1,2})(?::(\d{1,2}))?$/);
  if (c) return c[3] !== undefined ? +c[1] * 3600 + +c[2] * 60 + +c[3] : +c[1] * 60 + +c[2];
  const m = t.match(/^(\d*\.?\d+)\s*(us|µs|ms|s|sec|m|min|h|hr|hour|hours|d|day|days)?$/);
  if (!m) return NaN;
  const k: Record<string, number> = { us: 1e-6, 'µs': 1e-6, ms: 1e-3, s: 1, sec: 1, m: 60, min: 60, h: 3600, hr: 3600, hour: 3600, hours: 3600, d: 86400, day: 86400, days: 86400 };
  return +m[1] * (k[m[2] ?? 's'] ?? 1);
}

/** Axis label for a time before now, sized to the window. */
export function ago(dt: number, win: number): string {
  if (Math.abs(dt) < win * 1e-4) return 'now';
  const a = -dt;
  if (win < 0.1) return `-${(a * 1e3).toFixed(win < 0.01 ? 2 : 1)} ms`;
  if (win < 100) return `-${a.toFixed(win < 1 ? 3 : 2)} s`;
  const s = Math.round(a), h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, x = s % 60;
  return h ? `-${h}:${String(m).padStart(2, '0')}:${String(x).padStart(2, '0')}` : `-${m}:${String(x).padStart(2, '0')}`;
}
