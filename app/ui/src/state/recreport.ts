// The recording report (screen 73) as one HTML file. Pure: values come in, text goes out, so it is tested without the
// app. Every text the user can type (names, notes) goes through esc(). No scripts, no links, no logo.
import { eng } from '../shell/format.ts';

export const esc = (x: string) => x.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;').replace(/'/g, '&#39;');

export interface RepCheck { name: string; value: string; result: 'pass' | 'fail' | 'unknown'; why?: string }
export interface RepSel { name: string; from: string; dur: string; mean: string; peak: string; charge: string; energy: string }
/** One column of the plot: lowest and highest current of its samples. `gaps`: why values are
 *  missing (state/gapkind.ts). `marks`: where the numbered marks stand, 0 to 1. */
export interface RepPlot { mn: ArrayLike<number>; mx: ArrayLike<number>; gaps: ArrayLike<number>; log: boolean; marks?: number[] }
export interface RepMark { time: string; text: string }
export interface RepTotals { mean: number; peak: number; coulombs: number; joules: number; samples: number; lost: number; skipped: number; unmeasured: number }
export interface RepIn {
  name: string; started: string | undefined; unit: string; setV: number | null; limitA: number | null;
  runS: number; rate: string; /** What must be known of the current: uncorrected, load only. */ readings?: string; note: string; from: string | null; totals: RepTotals; plot: RepPlot; checks: RepCheck[]; sels: RepSel[]; marks?: RepMark[];
  charge: (c: number) => string; energy: (j: number) => string; version: string; fontCss?: string;
}

/** Totals from the engine's arrays: 0 mean A, 2 max A, 5 coulombs, 6 joules, 9 samples. `m`: samples without a value, as the statistics count them. */
export function totalsOf(t: ArrayLike<number>, m: Pick<RepTotals, 'lost' | 'skipped' | 'unmeasured'>): RepTotals {
  const none = !(t[9] > 0);
  return { mean: none ? NaN : t[0], peak: none ? NaN : t[2], coulombs: none ? NaN : t[5], joules: none ? NaN : t[6], samples: t[9], ...m };
}

const MONTHS = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December'];
export function dateText(iso: string | undefined): string {
  const d = iso ? new Date(iso) : null, p = (n: number) => String(n).padStart(2, '0');
  return d && !isNaN(+d) ? `${d.getDate()} ${MONTHS[d.getMonth()]} ${d.getFullYear()}, ${p(d.getHours())}:${p(d.getMinutes())}` : 'No date';
}
/** "4.000 s", "12 min 08 s", "1 h 02 min 08 s". */
export function runText(s: number): string {
  if (!isFinite(s) || s < 0) return '-';
  if (s < 59.9995) return `${s.toFixed(3)} s`;
  const r = Math.round(s), h = Math.floor(r / 3600), m = Math.floor((r % 3600) / 60), p = (n: number) => String(n).padStart(2, '0');
  return h ? `${h} h ${p(m)} min ${p(r % 60)} s` : `${m} min ${p(r % 60)} s`;
}
export const setupText = (r: Pick<RepIn, 'unit' | 'setV' | 'limitA' | 'runS' | 'rate'>) =>
  [r.unit || 'Unknown unit', r.setV === null ? null : `${+r.setV.toFixed(4)} V set`, r.limitA === null ? null : `${eng(r.limitA, 'A', 3)} limit`, `${runText(r.runS)} at ${r.rate}`].filter(Boolean).join(', ');

/** As the CSV says it (csvhead.ts). `load`: load only, µF on the output. */
export const readingsText = (bare: boolean, load: number | null = null) => (bare ? 'Readings uncorrected' : load === null ? '' : `Load only${load ? `, ${load} µF on the output` : ''}`);

/** Samples without a value that were not lost. */
const noValue = (t: RepTotals) => [t.skipped > 0 ? `Skipped ${t.skipped.toLocaleString('en')}` : '', t.unmeasured > 0 ? `Not measured ${t.unmeasured.toLocaleString('en')}` : ''].filter(Boolean);

/** Checks in the report: the user's, then lost samples. */
export function allChecks(r: Pick<RepIn, 'checks' | 'totals'>): RepCheck[] {
  const l = r.totals.lost;
  return [...r.checks, { name: 'No lost samples', value: String(l), result: l ? 'fail' : 'pass' }];
}

/** Current axis. Log: whole decades, at most six under the highest one. Linear: 1, 2 or 5 steps. */
export function axisOf(p: RepPlot): { lo: number; hi: number; ticks: number[]; pos: (v: number) => number } | null {
  let lo = Infinity, hi = -Infinity, pos = Infinity;
  for (let i = 0; i < p.mn.length; i++) {
    if (!isFinite(p.mn[i]) || !isFinite(p.mx[i])) continue;
    lo = Math.min(lo, p.mn[i]); hi = Math.max(hi, p.mx[i]);
    if (p.mn[i] > 0) pos = Math.min(pos, p.mn[i]); else if (p.mx[i] > 0) pos = Math.min(pos, p.mx[i]);
  }
  if (!isFinite(lo)) return null;
  const ticks: number[] = [];
  if (p.log && hi > 0) {
    const top = Math.log10(hi) + 0.08, low = Math.max(Math.log10(pos) - 0.16, top - 6.2);
    const a = Math.min(low, top - 1);
    for (let e = Math.ceil(a); e <= top; e++) ticks.push(10 ** e);
    // zero and negative values have no place on a log axis: they run out under the plot
    return { lo: 10 ** a, hi: 10 ** top, ticks, pos: v => (v > 0 ? (Math.log10(v) - a) / (top - a) : -1) };
  }
  const span = hi - lo || Math.abs(hi) || 1e-6, raw = span / 4, mag = 10 ** Math.floor(Math.log10(raw));
  const step = [1, 2, 5, 10].map(k => k * mag).find(s => s >= raw)!;
  const a = lo - span * 0.05, b = hi + span * 0.05;
  for (let k = Math.ceil(a / step); k * step <= b; k++) ticks.push(k * step);
  return { lo: a, hi: b, ticks, pos: v => (v - a) / (b - a) };
}

const W = 790, H = 190, L = 56;
/** The current as inline SVG: a line through the lowest and highest value of every column, broken where there is none.
 *  The ground says why: red lost, yellow skipped, grey not measured. */
export function plotSvg(p: RepPlot): string {
  const ax = axisOf(p), n = p.mn.length;
  if (!ax || !n) return '<p class="none">No samples to draw.</p>';
  const x = (i: number) => (L + (i + 0.5) / n * (W - L)).toFixed(1), y = (v: number) => (H - Math.max(-1, Math.min(2, ax.pos(v))) * H).toFixed(1);
  let d = '', pen = false, last = NaN;
  const holes: Record<1 | 2 | 3, [number, number][]> = { 1: [], 2: [], 3: [] };
  for (let i = 0; i < n; i++) {
    const kind = (p.gaps[i] === 4 ? 3 : p.gaps[i]) as 0 | 1 | 2 | 3;
    if (kind || !isFinite(p.mn[i]) || !isFinite(p.mx[i])) {
      pen = false;
      if (kind) { const l = holes[kind], h = l[l.length - 1]; if (h && h[1] === i) h[1] = i + 1; else l.push([i, i + 1]); }
      if (!isFinite(p.mn[i]) || !isFinite(p.mx[i])) continue;
    }
    // the end nearer to the last point first, so the line does not zigzag
    const up = !(Math.abs(p.mx[i] - last) < Math.abs(p.mn[i] - last)), a = up ? p.mn[i] : p.mx[i], b = up ? p.mx[i] : p.mn[i];
    d += `${pen ? 'L' : 'M'}${x(i)} ${y(a)}`;
    if (y(a) !== y(b)) d += `L${x(i)} ${y(b)}`; else if (!pen) d += 'h.5';
    last = b; pen = !kind;
  }
  const grid = ax.ticks.map(t => `<line x1="${L}" x2="${W}" y1="${y(t)}" y2="${y(t)}" stroke="#d9d9d9"/><text x="${L - 6}" y="${(+y(t) + 4).toFixed(1)}" text-anchor="end">${esc(eng(t, 'A', tickDigits(t, ax.ticks)))}</text>`).join('');
  const gaps = ([[3, '#ececec'], [2, '#fbe8c8'], [1, '#f6d5d2']] as const).flatMap(([k, c]) => holes[k].map(([a, b]) => `<rect x="${(L + a / n * (W - L)).toFixed(1)}" width="${Math.max(1, (b - a) / n * (W - L)).toFixed(1)}" y="0" height="${H}" fill="${c}"/>`)).join('');
  const marks = (p.marks ?? []).map((f, i) => { const mx = (L + f * (W - L)).toFixed(1); return `<line x1="${mx}" x2="${mx}" y1="0" y2="${H}" stroke="#161616" stroke-dasharray="3 3"/><text x="${mx}" y="${H + 11}" text-anchor="${f > 0.98 ? 'end' : f < 0.02 ? 'start' : 'middle'}">${i + 1}</text>`; }).join('');
  const note = [holes[1].length ? 'Red: samples lost.' : '', holes[2].length ? 'Yellow: skipped by the unit.' : '', holes[3].length ? 'Grey: not measured, nothing lost.' : ''].filter(Boolean).join(' ');
  return `<svg viewBox="0 -8 ${W} ${H + (marks ? 22 : 16)}" role="img" aria-label="Current over time"><clipPath id="c"><rect x="${L}" y="0" width="${W - L}" height="${H}"/></clipPath>${gaps}${grid}<path clip-path="url(#c)" d="${d}" fill="none" stroke="#1a7f37" stroke-width="1"/>${marks}</svg>${note ? `<p class="m" style="margin-bottom:12px">${note}</p>` : ''}`;
}
function tickDigits(t: number, all: number[]): number {
  for (const d of [1, 2, 3, 4]) if (new Set(all.map(v => eng(v, 'A', d))).size === all.length) return Math.max(d, String(Math.abs(Math.round(t))).length > 3 ? 4 : d);
  return 4;
}

const WORD = { pass: 'Pass', fail: 'Fail', unknown: 'Unknown' } as const;
export const CSS = `*{box-sizing:border-box}body{margin:0;background:#fff;color:#161616;font:13px/1.45 Barlow,system-ui,-apple-system,'Segoe UI',sans-serif;-webkit-print-color-adjust:exact;print-color-adjust:exact}
main{max-width:858px;margin:0 auto;padding:26px 34px 28px}header{display:flex;align-items:baseline;gap:20px;justify-content:space-between}
h1{font-size:22px;line-height:1.3;margin:0;font-weight:700;overflow-wrap:anywhere;min-width:0}header span{white-space:nowrap}.m,header span{color:#555}p{margin:0;overflow-wrap:anywhere}
svg{display:block;width:100%;margin:22px 0 12px;font-size:11px}svg text{fill:#444}.none{margin:24px 0;color:#555}
.t{display:grid;grid-template-columns:repeat(5,1fr);gap:10px;margin-bottom:16px}.t div{border-top:2px solid #161616;padding-top:5px;color:#555}.t b{display:block;color:#161616;font-size:18px;line-height:1.25;font-weight:700}
table{width:100%;border-collapse:collapse;margin:0 0 16px}td,th{border-top:1px solid #d9d9d9;padding:6px 12px 6px 0;text-align:left;font-weight:400;overflow-wrap:anywhere}th{color:#555}
.c td:nth-child(2){width:26%}.c td:last-child{width:12%;text-align:right;padding-right:0;font-weight:700}.pass{color:#137333}.fail{color:#c5221f}.unknown{color:#8a5a00}.k td:nth-child(1){width:10%}.k td:nth-child(2){width:26%}.s td+td,.s th+th{text-align:right}.s td:last-child,.s th:last-child{padding-right:0}
@media(max-width:620px){main{padding:18px}.t{grid-template-columns:repeat(2,1fr)}header{display:block}}`;

export function reportHtml(r: RepIn): string {
  const t = r.totals;
  const tile = (k: string, v: string) => `<div>${k}<b>${esc(v)}</b></div>`;
  const rows = allChecks(r).map(c => `<tr><td>${esc(c.name)}</td><td>${esc(c.value)}${c.why ? ` <span class="m">${esc(c.why)}</span>` : ''}</td><td class="${c.result}">${WORD[c.result]}</td></tr>`).join('');
  const sels = r.sels.length ? `<table class="s"><tr>${['Selection', 'Start', 'Length', 'Mean', 'Peak', 'Charge', 'Energy'].map(h => `<th>${h}</th>`).join('')}</tr>${r.sels.map(s =>
    `<tr>${[s.name, s.from, s.dur, s.mean, s.peak, s.charge, s.energy].map(v => `<td>${esc(v)}</td>`).join('')}</tr>`).join('')}</table>` : '';
  const marks = r.marks?.length ? `<table class="k"><tr><th>Mark</th><th>Time</th><th>Text</th></tr>${r.marks.map((m, i) => `<tr><td>${i + 1}</td><td>${esc(m.time)}</td><td>${esc(m.text)}</td></tr>`).join('')}</table>` : '';
  const lines = [setupText(r), r.readings ?? '', r.from ? `Made from ${r.from}` : '', r.note].filter(Boolean).map(x => `<p class="m">${esc(x)}</p>`).join('');
  return `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>${esc(r.name)}</title><style>${r.fontCss ?? ''}${CSS}</style></head>
<body><main><header><h1>${esc(r.name)}</h1><span>${esc(dateText(r.started))}</span></header>${lines}
${plotSvg(r.plot)}
<div class="t">${tile('Mean current', eng(t.mean, 'A', 4))}${tile('Peak current', eng(t.peak, 'A', 4))}${tile('Charge', r.charge(t.coulombs))}${tile('Energy', r.energy(t.joules))}${tile('Lost samples', t.lost.toLocaleString('en'))}</div>
${t.lost ? '<p class="m" style="margin-bottom:12px">Lost samples are left out of every figure.</p>' : ''}${noValue(t).length ? `<p class="m" style="margin-bottom:12px">${noValue(t).join(', ')} samples.</p>` : ''}<table class="c">${rows}</table>
${marks}${sels}</main></body></html>
`;
}

/** The report as text for the clipboard, tab between columns. */
export function reportText(r: RepIn): string {
  const t = r.totals, one = (x: string) => x.replace(/\s+/g, ' ').trim();
  return [one(r.name), dateText(r.started), one(setupText(r)), ...(r.readings ? [r.readings] : []), ...(r.from ? [`Made from ${one(r.from)}`] : []), ...(r.note ? [one(r.note)] : []), '',
    `Mean current\t${eng(t.mean, 'A', 4)}`, `Peak current\t${eng(t.peak, 'A', 4)}`, `Charge\t${r.charge(t.coulombs)}`, `Energy\t${r.energy(t.joules)}`, `Lost samples\t${t.lost}`, `Skipped\t${t.skipped}`, `Not measured\t${t.unmeasured}`, '',
    ...allChecks(r).map(c => `${one(c.name)}\t${c.value}\t${WORD[c.result]}${c.why ? `\t${c.why}` : ''}`),
    ...(r.marks?.length ? ['', 'Mark\tTime\tText', ...r.marks.map((m, i) => `${i + 1}\t${m.time}\t${one(m.text)}`)] : []),
    ...(r.sels.length ? ['', 'Selection\tStart\tLength\tMean\tPeak\tCharge\tEnergy', ...r.sels.map(s => [one(s.name), s.from, s.dur, s.mean, s.peak, s.charge, s.energy].join('\t'))] : [])].join('\n') + '\n';
}
/** A name Windows accepts as a file name. */
export const fileName = (n: string) => n.replace(/[\\/:*?"<>|\x00-\x1f]+/g, '-').replace(/[. ]+$/, '').slice(0, 120) || 'recording';
