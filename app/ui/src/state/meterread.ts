// What a multimeter says, as a number: answers of any meter, and what the user types. Pure, for the tests.

export type Kind = 'V' | 'A';
/** `step`: the smallest step the answer shows, in V or A. `unit` null: the meter named none. */
export interface Reading { value: number; unit: Kind | 'other' | null; over: boolean; step: number; ac: boolean }

const DIG = String.raw`(?:\d+(?:[.,]\d*)?|[.,]\d+)(?:\s?[eE][+-]?\d+)?`, NUM = `[+-]?\\s?${DIG}`;
const PRE: Record<string, number> = { n: 1e-9, u: 1e-6, 'µ': 1e-6, 'μ': 1e-6, m: 1e-3, k: 1e3, M: 1e6 };
/** Prefix and unit behind a number: V, VDC, V DC, mV, µA, A DC, VOLT. */
const AFTER = /^\s*([nuµμmkM]?)\s?(V(?:olts?|OLTS?)?|A(?:mps?|MPS?)?)(?![a-z]{2})\s*-?_?(DC|AC|dc|ac)?/;
const OTHER = /^\s*(?:[nuµμmkMG]?\s?(?:Hz|HZ|F|W|S|°?C|°?F|Ohms?|OHMS?|Ω|%|dBm?|K))(?![a-z])/;
/** In front of it: "DCV 3.3", "NDCV+3.3E+0", "V: 3.3", "DC mV 12". */
const BEFORE = /(?:^|[\s,;:])[NO]?(DC|AC)?\s?([uµμm]?)(V|I|A)(DC|AC)?\s*[:=]?\s*$/i;
const OVER = /(?:\bO\.?\s?V?\.?L\.?D?\b|\b0\.?L\b|OVER|OVRFLW|OFL|-{4,})/i;

/** A number as meters and people write it: point or comma, thousands, E notation. */
export function toNumber(t: string): number {
  let s = t.replace(/\s/g, '');
  // 1,234.5 has thousands. One comma without a point is a decimal comma.
  s = s.includes('.') ? s.replace(/,/g, '') : s.replace(',', '.');
  return Number(s);
}
const stepOf = (t: string) => {
  const m = /(?:[.,](\d*))?(?:\s?[eE]([+-]?\d+))?$/.exec(t.replace(/\s/g, ''));
  return 10 ** (Number(m?.[2] ?? 0) - (m?.[1]?.length ?? 0));
};
/** Dates and times in front of a reading are no reading. */
const noClock = (s: string) => s.replace(/\b\d{1,4}[-/.]\d{1,2}[-/.]\d{2,4}\b(?!\s?[VA])/g, x => (/^\d+\.\d+$/.test(x) ? x : ' ')).replace(/\b\d{1,2}:\d{2}(?::\d{2}(?:[.,]\d+)?)?\b/g, ' ');

/** The first reading in an answer, or null when there is none. Takes lines in any number and with any ending. */
export function parseReading(raw: string): Reading | null {
  const lines = raw.replace(/\0/g, '').split(/[\r\n]+/).map(s => noClock(s.trim()).replace(/^[\s,;]+/, '')).filter(Boolean);
  // Some meters say "0" first: the command was taken.
  if (lines.length > 1 && /^\d$/.test(lines[0])) lines.shift();
  for (const s of lines) {
    // A list, as SCPI sends it: its first value is the reading.
    const list = /^[+-]?\d+\.\d*(?:[eE][+-]?\d+)?\s*[A-Za-z]*\s*,/.test(s) || /^[+-]?\d+[eE][+-]?\d+\s*,/.test(s);
    const first = list ? s.slice(0, s.indexOf(',')) : s, behind = list ? s.slice(s.indexOf(',')) : '';
    // A number belongs to no word: the 4 of "CH4" is none.
    const m = new RegExp(`(?<!\\d|\\d[eE])[+-]\\s?${DIG}|(?<![A-Za-z]\\d*|\\d)${DIG}`).exec(first) ?? new RegExp(`(?<=(?:DC|AC|V|A|I))${DIG}`).exec(first);
    const over = OVER.exec(first);
    if (over && (!m || over.index <= m.index)) return { value: NaN, unit: null, over: true, step: NaN, ac: false };
    if (!m) { if (/^[+-]?(inf|nan)/i.test(first)) return { value: NaN, unit: null, over: true, step: NaN, ac: false }; continue; }
    const v = toNumber(m[0]), rest = first.slice(m.index + m[0].length), a = AFTER.exec(rest), b = a ? null : BEFORE.exec(first.slice(0, m.index));
    if (!isFinite(v)) continue;
    if (Math.abs(v) >= 9e36) return { value: NaN, unit: null, over: true, step: NaN, ac: false };
    const mul = a ? PRE[a[1]] ?? 1 : b?.[2] ? PRE[b[2].toLowerCase()] ?? 1 : 1;
    const word = a?.[2][0].toUpperCase() ?? b?.[3].toUpperCase() ?? (/,\s*"?[NO]?(?:DC)?(V|A)(?:DC|AC)?\b/i.exec(behind)?.[1].toUpperCase());
    const unit: Reading['unit'] = word === 'V' ? 'V' : word === 'A' || word === 'I' ? 'A' : OTHER.test(rest) ? 'other' : null;
    const ac = /AC/i.test(`${a?.[3] ?? ''}${b?.[1] ?? ''}${b?.[4] ?? ''}`) || /\b[VA]AC\b/i.test(behind);
    return { value: v * mul, unit, over: false, step: stepOf(m[0]) * mul, ac };
  }
  return null;
}

export type Scale = 'V' | 'mV' | 'A' | 'mA' | 'µA';
export const SCALE: Record<Scale, number> = { V: 1, mV: 1e-3, A: 1, mA: 1e-3, 'µA': 1e-6 };
/** What the user typed. Without a unit it is in `scale`, the unit shown beside the field. */
export function parseTyped(text: string, want: Kind, scale: Scale): { value: number; step: number } | { error: string } | null {
  const t = text.trim();
  if (!t) return null;
  const m = new RegExp(`^(${NUM})\\s*([a-zA-Zµμ ]*)$`).exec(t);
  if (!m) return { error: /\d/.test(t) ? 'Type one number.' : 'Type the number on the meter.' };
  const v = toNumber(m[1]), step = stepOf(m[1]), u = m[2].replace(/\s/g, '');
  if (!isFinite(v)) return { error: 'Type one number.' };
  if (!u) return { value: v * SCALE[scale], step: step * SCALE[scale] };
  const k = /^([nuµμmM]?)(v|a)(dc)?$/i.exec(u);
  if (!k) return { error: `Unknown unit: ${u}` };
  if (k[2].toUpperCase() !== want) return { error: want === 'V' ? 'That is a current. Read the volts.' : 'That is a voltage. Read the amps.' };
  const mul = k[1] ? PRE[k[1] === 'M' ? 'm' : k[1]] ?? 1 : 1;
  return { value: v * mul, step: step * mul };
}

/** Why a meter value cannot be right beside the unit's own reading. `fix`: the value it would be with another unit. */
export interface Doubt { text: string; fix?: { value: number; scale: Scale } }
/** What the unit may be off by before a calibration: a wide window, no judgement of the calibration. */
export const room = (kind: Kind, unit: number) => (kind === 'V' ? 0.1 + Math.abs(unit) * 0.03 : Math.max(5e-6, Math.abs(unit) * 0.1));
const near = (kind: Kind, a: number, b: number) => Math.abs(a - b) <= room(kind, b);
const SCALES: Record<Kind, Scale[]> = { V: ['V', 'mV'], A: ['A', 'mA', 'µA'] };

export function doubt(kind: Kind, meter: number, unit: number, scale?: Scale): Doubt | null {
  if (near(kind, meter, unit)) return null;
  const big = Math.abs(unit) > room(kind, 0) * 2;
  if (big) {
    if (scale) for (const s of SCALES[kind]) {
      const v = meter / SCALE[scale] * SCALE[s];
      if (s !== scale && near(kind, v, unit)) return { text: `That looks like ${s}, not ${scale}.`, fix: { value: v, scale: s } };
    } else for (const f of [1e-3, 1e-6, 1e3, 1e6]) if (near(kind, meter * f, unit)) return { text: 'The meter answers in another unit.' };
    if (near(kind, -meter, unit)) return { text: 'Plus and minus are swapped.' };
    if (Math.abs(meter) < Math.abs(unit) * 0.02) return { text: kind === 'V' ? 'The meter sees no voltage.' : 'The meter sees no current.' };
  }
  return { text: 'Too far from the unit. Check the dial, the range and the leads.' };
}

/* ---------- Standing still ---------- */
export interface At { t: number; value: number; step: number }
/** Of the last readings: their mean, and the span between the highest and the lowest. Every reading stays in `all`. */
export interface Still { still: boolean; mean: number; span: number; n: number; waited: number; limit: number; all: At[] }
export const STILL_N = 5;
/** How far the readings may be apart: the meter's own last digit, or what a good meter's noise is. */
export const stillLimit = (kind: Kind, v: number, step: number) => Math.max(3 * (isFinite(step) ? step : 0), Math.abs(v) * 30e-6, kind === 'V' ? 30e-6 : 20e-9);

/** The meter stands still when its last five readings lie close together and do not walk one way. Time in seconds. */
export function stillOf(kind: Kind, all: At[], n = STILL_N): Still {
  const last = all.slice(-n), v = last.map(r => r.value), mean = v.reduce((a, b) => a + b, 0) / (v.length || 1);
  const span = v.length ? Math.max(...v) - Math.min(...v) : NaN, limit = stillLimit(kind, mean, last[last.length - 1]?.step ?? NaN);
  const walks = v.length >= 4 && span > limit / 3 && (v.every((x, i) => !i || x > v[i - 1]) || v.every((x, i) => !i || x < v[i - 1]));
  return { still: v.length >= n && span <= limit && !walks, mean, span, n: v.length, waited: all.length ? all[all.length - 1].t - all[0].t : 0, limit, all };
}

/** Whole steps a meter shows at a reading, as digits: 3.3001 V is 4.5, 3.30012 V is 5.5. Null without a reading. */
export function digitsOf(value: number, step: number): number | null {
  if (!(step > 0) || !(Math.abs(value) > 0)) return null;
  return Math.floor(Math.log10(Math.abs(value) / step) + 1e-9) + 0.5;
}
