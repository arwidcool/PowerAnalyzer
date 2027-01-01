// Recording report (screen 73): the file itself is the preview, in a frame that runs no script.
import { useEffect, useMemo, useState } from 'preact/hooks';
import f400 from '@/assets/fonts/barlow-latin-400-normal.woff2?url';
import f700 from '@/assets/fonts/barlow-latin-700-normal.woff2?url';
import { tabs, activeTab, type Tab } from '@/state/capture';
import { SPS } from '@/state/stream';
import { sels, statsFor } from '@/state/sel';
import { rowOf } from '@/state/selmath';
import { checks, checked, outcomes, refreshAnalysis, wanted } from '@/state/analysis';
import { checkName, kindOf } from '@/state/checkmath';
import { readingsText, reportHtml, reportText, totalsOf, fileName, runText, type RepIn } from '@/state/recreport';
import { loadCap, loadOnly } from '@/state/alone';
import { logI } from '@/state/view';
import { closeDialog, showToast } from '@/state/ui';
import { copyText } from '@/state/clip';
import { saveBytes } from '@/link/desktop';
import { Dialog } from './Modal';
import { eng } from './format';
import { fmtE, fmtQ } from './Selections';
import { valueText } from './Checks';
import { rateText } from './RecInfo';
import { clockText, startedOf } from '@/state/clocktext';
import { clockOn, clockWhy, wallOf } from '@/state/clock';
import { marks, marksOf } from '@/state/marks';

/** Barlow inside the file, so it looks the same on a PC without it. Without the fonts the file uses the PC's own. */
let fontCss: Promise<string> | null = null;
export function reportFont(): Promise<string> {
  const one = async (url: string, w: number) => {
    const r = await fetch(url); if (!r.ok) throw new Error(`HTTP ${r.status}`);
    const b = new Uint8Array(await r.arrayBuffer());
    let s = ''; for (let i = 0; i < b.length; i += 0x8000) s += String.fromCharCode(...b.subarray(i, i + 0x8000));
    return `@font-face{font-family:Barlow;font-weight:${w};src:url(data:font/woff2;base64,${btoa(s)}) format('woff2')}`;
  };
  return fontCss ??= Promise.all([one(f400, 400), one(f700, 700)]).then(x => x.join('\n')).catch(e => { fontCss = null; throw e; });
}

/** Everything the report says about one recording tab. */
export function reportIn(tab: Tab, font = ''): RepIn {
  const c = tab.cap, h = c.header, row = 1 / c.rate;
  const g = c.cols(c.t0, c.t1 + row / 2, Math.min(734, Math.max(1, c.n)));
  const a = checked.value?.tab === tab.id ? checked.value : null;
  const rate = h?.from?.rate ?? c.means?.rate ?? (c.source || c.rate >= SPS ? SPS : c.rate);
  return {
    name: c.name, started: startedOf(h), unit: h?.unit ?? '', setV: h?.setV ?? null, limitA: h?.limitA ?? null,
    runS: c.n ? c.t1 - c.t0 + row : 0, rate: rateText(rate) + (c.means ? ', mean, min and max, no raw samples' : !c.source && c.rate < SPS && !h?.from?.rate ? ', min, max and mean rows' : ''),
    readings: readingsText(c.uncorrected, loadOnly.value && c.source ? loadCap.value : null), note: c.note, from: h?.from?.name ?? null, totals: totalsOf(c.totals, c.counters),
    plot: { mn: g.amps.mn, mx: g.amps.mx, gaps: g.gaps, log: logI.value, marks: marksOf(tab.id).map(m => Math.min(1, Math.max(0, (m.t - c.t0) / Math.max(row, c.t1 - c.t0)))) },
    marks: marksOf(tab.id).map(m => ({ time: clockOn.value && !clockWhy(tab.id) ? clockText(wallOf(tab.id, m.t)) : runText(Math.max(0, m.t - c.t0)), text: m.text })),
    checks: outcomes(a).map(({ c: k, o }) => ({ name: `${checkName(k)} ${kindOf(k.kind).max ? 'under' : 'over'} ${valueText(k.kind, k.limit).replace(/(\.\d*?)0+ /, '$1 ').replace('. ', ' ')}`, value: valueText(k.kind, o.value), result: o.result, why: o.why })),
    sels: sels.value.filter(s => s.tab === tab.id).map(s => {
      const r = rowOf(statsFor(tab.id, s.t0, s.t1));
      return { name: s.name, from: runText(Math.max(0, s.t0 - c.t0)), dur: runText(s.t1 - s.t0), mean: eng(r.meanI, 'A', 4), peak: eng(r.maxI, 'A', 4), charge: fmtQ(r.charge), energy: fmtE(r.energy) };
    }),
    charge: fmtQ, energy: fmtE, version: __PA_VERSION__, fontCss: font,
  };
}

export function RecReport() {
  const tab = tabs.value.find(t => t.id === activeTab.value);
  const [font, setFont] = useState<string | null>(null);
  const [tall, setTall] = useState(497);
  useEffect(() => { let on = true; reportFont().then(f => on && setFont(f), () => on && setFont('')); return () => { on = false; }; }, []);
  useEffect(() => { const was = wanted.peek(); wanted.value = true; if (checks.peek().length) refreshAnalysis(true); return () => { wanted.value = was; }; }, [tab?.id]);
  const rep = useMemo(() => (tab && font !== null ? reportIn(tab, font) : null), [tab, font, checked.value, checks.value, sels.value, logI.value, marks.value, clockOn.value]);
  const html = useMemo(() => (rep ? reportHtml(rep) : ''), [rep]);
  if (!tab) return <Dialog title="Recording report" width={520} foot={<button class="btn2 pri" onClick={closeDialog}>Close</button>}><div class="dlg-b"><p class="lead">Open a recording first.</p></div></Dialog>;
  const copy = () => void copyText(reportText(rep!)).then(ok => ok && showToast('Report copied.', 1800, { kind: 'ok' }));
  const save = async () => {
    try { const n = await saveBytes(new TextEncoder().encode(html), `${fileName(tab.cap.name)}.html`, { name: 'HTML report', ext: 'html' }); if (n) { showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' }); closeDialog(); } }
    catch (e) { showToast(`Report not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
  };
  // The frame is same-origin so its height can be read; sandboxed without scripts it can run nothing.
  const fit = (e: Event) => { const d = (e.currentTarget as HTMLIFrameElement).contentDocument; if (d) setTall(d.documentElement.scrollHeight); };
  return (
    <Dialog title="Recording report" width={900} cls="files recrep" foot={<><span class="fl">Plot, totals, checks, set-up</span>
      <button class="btn2" disabled={!rep} onClick={copy}>Copy</button><button class="btn2 pri" data-primary disabled={!rep} onClick={() => void save()}>Save as HTML</button></>}>
      <div class="dlg-b"><iframe title="Report" sandbox="allow-same-origin" srcdoc={html} style={`height:${tall}px`} onLoad={fit} /></div>
    </Dialog>
  );
}
