// The calibration report as one HTML file: unit, meter, every point, errors before and after. Pure.
import { esc } from './recreport.ts';
import { LEFT, STEPS, stillOff, verdicts, taken, type Row } from './calguide.ts';

export interface CalReport { date: Date; unit: string; serial: string; firmware: string; meter: string; load: string; rows: Row[]; saved: boolean; skipped: string[]; fontCss?: string }
const p2 = (n: number) => String(n).padStart(2, '0');
export const stamp = (d: Date) => `${d.getFullYear()}-${p2(d.getMonth() + 1)}-${p2(d.getDate())}`;
/** Amps in the scale of the point, so a column reads well. */
export const show = (v: number, k: 'V' | 'A', ref = v) => {
  if (!isFinite(v)) return '-';
  if (k === 'V') return `${v.toFixed(5)} V`;
  const a = Math.abs(ref), [m, u] = a < 1e-3 ? [1e6, 'µA'] : a < 1 ? [1e3, 'mA'] : [1, 'A'];
  return `${(v * m).toFixed(u === 'A' ? 5 : u === 'mA' ? 5 : 3)} ${u}`;
};
/** An error, signed, in the scale that fits it. */
export function errText(v: number, k: 'V' | 'A'): string {
  if (!isFinite(v)) return '-';
  const a = Math.abs(v), [m, u] = k === 'V' ? (a < 1e-3 ? [1e6, 'µV'] : [1e3, 'mV']) : a < 1e-6 ? [1e9, 'nA'] : a < 1e-3 ? [1e6, 'µA'] : [1e3, 'mA'], x = a * m;
  const t = x >= 99.95 ? x.toFixed(0) : x >= 9.995 ? x.toFixed(1) : x.toFixed(2);
  return `${v < 0 && Number(t) ? '-' : '+'}${t} ${u}`;
}
const CSS = `*{box-sizing:border-box}body{margin:0;background:#F5F5F5;color:#1A1A1A;font:500 14px/1.45 Barlow,sans-serif;font-variant-numeric:tabular-nums}main{max-width:900px;margin:0 auto;padding:32px;background:#FFF;border-top:2px solid #FF6B00;min-height:100vh}h1{font-size:28px;margin:0 0 4px}h2{font-size:16px;margin:28px 0 8px}p{margin:0 0 8px;color:#666}dl{display:grid;grid-template-columns:140px 1fr;gap:5px 12px;margin:20px 0}dt{color:#666}dd{margin:0;font-weight:600}table{width:100%;border-collapse:collapse;font-size:13px}th{font-size:10px;font-weight:500;letter-spacing:.12em;text-transform:uppercase;color:#666;text-align:right;padding:0 0 6px 8px;border-bottom:1px solid #C4C4C4}td{text-align:right;padding:6px 0 6px 8px;border-bottom:1px solid #E0E0E0;white-space:nowrap}th:first-child,td:first-child{text-align:left;padding-left:0}.bad{color:#C22B2B;font-weight:600}.w{overflow-x:auto}details{margin-top:24px}td.all{white-space:normal;text-align:left;font-size:11px}@media print{body{background:#FFF}main{padding:0}}`;

export function calReport(r: CalReport): string {
  const name = (s: string) => STEPS.find(x => x.id === s)?.name ?? s, t = (v: string) => esc(v || '-');
  const sum = verdicts(r.rows).map(v => `<tr><td>${name(v.step)}</td>${v.checked ? `<td>${errText(v.before, v.step === 'VOLT' ? 'V' : 'A').slice(1)}</td><td${v.worse ? ' class="bad"' : ''}>${errText(v.after, v.step === 'VOLT' ? 'V' : 'A').slice(1)}</td>` : '<td colspan="2">Not checked</td>'}</tr>`).join('');
  const table = (step: string) => {
    const rows = r.rows.filter(x => x.step === step); if (!rows.length) return '';
    return `<h2>${name(step)}</h2><div class="w"><table><tr><th>Point</th><th>Meter</th><th>Unit before</th><th>Error before</th><th>Unit after</th><th>Error after</th><th>Readings</th><th>Spread</th></tr>${rows.map(x => {
      const at = x.kind === 'V' ? `${+x.setV.toFixed(4)} V` : show(x.setA, 'A'), what = `${at}${x.check ? ', check' : ''}`;
      return taken(x) ? `<tr><td>${what}</td><td>${show(x.meter, x.kind)}</td><td>${show(x.before, x.kind, x.meter)}</td><td>${errText(x.before - x.meter, x.kind)}</td><td>${show(x.after, x.kind, x.meter)}</td><td>${errText(x.after - x.meter, x.kind)}</td><td>${x.count || 1}</td><td>${x.count > 1 ? errText(x.span, x.kind).slice(1) : '-'}</td></tr>`
        : `<tr><td>${what}</td><td colspan="7">${LEFT[x.state] ?? 'Not taken'}</td></tr>`;
    }).join('')}</table></div>`;
  };
  const many = r.rows.filter(x => x.all.length > 1);
  const raw = many.length ? `<details><summary>Every meter reading</summary><table>${many.map(x => `<tr><td>${name(x.step)}, ${x.kind === 'V' ? `${+x.setV.toFixed(4)} V` : show(x.setA, 'A')}</td><td class="all">${x.all.map(v => show(v, x.kind, x.meter)).join(', ')}</td></tr>`).join('')}</table></details>` : '';
  return `<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>PowerAnalyzer calibration ${stamp(r.date)}</title><style>${r.fontCss ?? ''}${CSS}</style></head><body><main>
<h1>Calibration</h1><p>${stamp(r.date)}, ${p2(r.date.getHours())}:${p2(r.date.getMinutes())}</p>
<dl><dt>Unit</dt><dd>${t(r.unit)}</dd><dt>Serial number</dt><dd>${t(r.serial)}</dd><dt>Firmware</dt><dd>${t(r.firmware)}</dd><dt>Meter</dt><dd>${t(r.meter)}</dd><dt>Load</dt><dd>${t(r.load)}</dd><dt>Result</dt><dd>${r.saved ? 'Saved in the unit' : 'Not saved'}</dd>${r.skipped.length ? `<dt>Left out</dt><dd>${t(r.skipped.join(', '))}</dd>` : ''}</dl>
<h2>Largest error</h2><table><tr><th>Step</th><th>Before</th><th>After</th></tr>${sum}</table><p>Measured at points between the calibrated ones, marked check.</p>${stillOff(r.rows).map(x => `<p class="bad">${x.kind === 'V' ? `${+x.setV.toFixed(4)} V` : show(x.setA, 'A')}: still off by ${errText(x.after - x.meter, x.kind)}.</p>`).join('')}
${STEPS.map(s => table(s.id)).join('')}${raw}
</main></body></html>`;
}
