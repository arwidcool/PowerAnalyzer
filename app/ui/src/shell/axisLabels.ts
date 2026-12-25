// Value labels of the plot axes: plain labels, an offset from one base when the span is small against the level
// ("3.3000 V +" with "0", "-1.0 mV"), and log axes with less than two decades. BetterSPICE does it in
// panels/analysis/axisLabels.ts. No import of the app: this file runs in the node tests.

export const PREFIX: [number, string][] = [[1, ''], [1e-3, 'm'], [1e-6, 'µ'], [1e-9, 'n']];
export const pow10 = (k: number) => Number('1e' + k);
const pre = (top: number) => PREFIX.find(([m]) => top >= m * 0.9995) ?? PREFIX[PREFIX.length - 1];
const minus = (t: string) => t.replace(/^-/, '−');
const exp10 = (v: number) => Math.floor(Math.log10(v) + 1e-9);

/** Decimals that write a step exactly (2.5 needs one), never more than resolve a tenth of it. */
export function decimals(s: number): number {
  const kmax = Math.min(12, Math.max(0, Math.ceil(1 - Math.log10(s) - 1e-9)));
  let k = 0;
  while (k < kmax && Math.abs(Math.round(s * pow10(k)) - s * pow10(k)) > 1e-6 * s * pow10(k)) k++;
  return k;
}
/** Labels for evenly spaced ticks: one prefix for the axis (from the largest tick), the decimals the step needs. */
export function tickLabels(ticks: number[], unit: string): string[] {
  if (!ticks.length) return [];
  const step = ticks.length > 1 ? Math.abs(ticks[1] - ticks[0]) : Math.abs(ticks[0]) || 1;
  const [m, p] = pre(Math.max(...ticks.map(Math.abs)));
  const k = decimals(step / m);
  return ticks.map(v => (Math.abs(v) < step * 1e-6 ? `0 ${p}${unit}` : `${minus((v / m).toFixed(k))} ${p}${unit}`));
}

/** Digits a label has when it reads to a tenth of the step, as a reading does: 3.3 V in steps of 1 mV is 3.3000, five. */
export const labelDigits = (top: number, step: number) => (top > 0 && step > 0 ? Math.max(1, exp10(top) - exp10(step) + 2) : 1);
export const OFFSET_DIGITS = 5;

export interface AxisText { base: string | null; baseValue: number; labels: string[] }

/** Labels for the evenly spaced ticks an axis shows, `step` apart. From OFFSET_DIGITS digits on, one tick (the
 *  roundest, the highest of equals) is the base and every label is the distance to it. `fits`: room for the base. */
export function axisLabels(ticks: number[], step: number, unit: string, fits: (t: string) => boolean = () => true): AxisText {
  const top = ticks.length ? Math.max(...ticks.map(Math.abs)) : 0;
  if (ticks.length < 2 || labelDigits(top, step) < OFFSET_DIGITS) return { base: null, baseValue: 0, labels: tickLabels(ticks, unit) };
  const e = exp10(step) - 1;
  // Counted in tenths of the step's decade: whole numbers, so the trailing zeros are exact.
  const count = (v: number) => Math.round(e < 0 ? v * pow10(-e) : v / pow10(e));
  const zeros = (v: number) => { let n = Math.abs(count(v)), z = 0; while (n && n % 10 === 0) { n /= 10; z++; } return z; };
  const base = ticks.reduce((a, b) => (zeros(b) > zeros(a) || (zeros(b) === zeros(a) && b > a) ? b : a));
  const [mo, po] = pre(Math.max(...ticks.map(t => Math.abs(t - base))));
  const ko = Math.max(decimals(step / mo), step / mo < 9.995 ? 1 : 0);
  const labels = ticks.map(t => (Math.abs(t - base) < step * 1e-3 ? '0' : `${minus(((t - base) / mo).toFixed(ko))} ${po}${unit}`));
  const [mb, pb] = pre(Math.abs(base));
  const need = decimals(step / mb), full = Math.min(12, Math.max(need, Math.round(ko + Math.log10(mb / mo))));
  const text = (k: number) => `${minus((base / mb).toFixed(k))} ${pb}${unit} +`;
  let k = full;
  while (k > need && !fits(text(k))) k--;
  // Still too wide: only zeros may go, the base stays exact.
  while (k > 0 && !fits(text(k)) && (base / mb).toFixed(k).endsWith('0')) k--;
  return { base: text(k), baseValue: base, labels };
}

/** Where each label goes. `ys`: the ticks' lines from the top down. With a base label at `first`, a label may move down
 *  up to `shift` px to stay clear of it. null: no room, the line stays without a label. */
export function placeLabels(ys: number[], first: number | null, bottom: number, gap = 12, shift = 7): (number | null)[] {
  let last = first ?? -Infinity;
  return ys.map((y, i) => {
    const least = last + gap;
    if (y >= least) { last = y; return y; }
    const next = ys[i + 1] ?? Infinity;
    if (first === null || least - y > shift || least > bottom || next < least + gap) return null;
    last = least; return least;
  });
}

/** Ticks of a log axis: decades, with 2 and 5 between them, or even steps when fewer than two decades are shown. */
export function logTicks(min: number, max: number, unit: string): { ticks: number[]; labels: string[] } {
  const one = (v: number) => { const [m, p] = pre(v); return `${+(v / m).toPrecision(6)} ${p}${unit}`; };
  const from = Math.floor(Math.log10(min) + 1e-9), to = Math.ceil(Math.log10(max) - 1e-9);
  const pick = (muls: number[]) => {
    const out: number[] = [];
    for (let e = from; e <= to; e++) for (const k of muls) { const v = +(k * pow10(e)).toPrecision(6); if (v >= min * (1 - 1e-9) && v <= max * (1 + 1e-9)) out.push(v); }
    return out;
  };
  let t = pick([1]);
  if (t.length < 2) t = pick([1, 2, 5]);
  if (t.length >= 2) return { ticks: t, labels: t.map(one) };
  const raw = (max - min) / 4, m = Math.pow(10, Math.floor(Math.log10(raw)));
  const st = [1, 2, 2.5, 5, 10].map(x => x * m).find(x => x >= raw * (1 - 1e-9)) ?? 10 * m;
  t = [];
  for (let v = Math.ceil(min / st - 1e-9) * st; v <= max + st * 1e-9; v += st) t.push(+v.toPrecision(12));
  return { ticks: t, labels: tickLabels(t, unit) };
}
