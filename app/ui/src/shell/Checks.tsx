// Pass and fail checks (screen 61): the dock tab. A recording is judged as a whole, the live view by what it shows.
// Lost samples give Unknown, never Pass. Checks are kept with the settings and saved in the project.
import { nSamples } from '@/state/samplecount';
import { when } from '@/state/clocktext';
import { useEffect, useRef, useState } from 'preact/hooks';
import { checks, checked, addCheck, editCheck, removeCheck, outcomes, measured, failTime, namesOf, refreshAnalysis, wanted } from '@/state/analysis';
import { KINDS, kindOf, checkName, summary, type Check, type CheckKind } from '@/state/checkmath';
import { loadCap, loadOnly } from '@/state/alone';
import { tabs } from '@/state/capture';
import { readingsText } from '@/state/recreport';
import { uncorrected } from '@/state/stream';
import { activeProfile } from '@/state/limits';
import { projName } from '@/state/project';
import { tabName, mainSel, originOf, toolSel } from '@/state/sel';
import { hold } from '@/state/view';
import { saveBytes } from '@/link/desktop';
import { showToast } from '@/state/ui';
import { eng, span, numIn } from './format';
import { fmtQ } from './Selections';
import { showSpan } from './SelTool';
import { CheckActs, setCheckWords } from './CheckActs';

const UNIT = { A: 'mA', C: 'µC', V: 'V' } as const;
const SCALE = { A: 1e3, C: 1e6, V: 1 } as const;
export const valueText = (k: CheckKind, v: number) => (!isFinite(v) ? '-' : kindOf(k).unit === 'C' ? fmtQ(v) : eng(v, kindOf(k).unit, kindOf(k).unit === 'V' ? 5 : 4));
export const limitText = (c: Check) => `${kindOf(c.kind).max ? 'Max' : 'Min'} ${valueText(c.kind, c.limit)}`;
setCheckWords(valueText, limitText);
const WORD = { pass: 'Pass', fail: 'Fail', unknown: 'Unknown' } as const;
const device = () => activeProfile.value?.name ?? projName.value;
const spanText = () => { const a = checked.value; return !a ? '' : a.tab ? `${tabName(a.tab)}, ${span(a.t1 - a.t0)}` : `Live, ${span(a.t1 - a.t0)}`; };

function goToFail() {
  const a = checked.value; if (!a) return;
  for (const { c, o } of outcomes(a)) {
    if (o.result !== 'fail') continue;
    const t = failTime(c, a); if (t === null) continue;
    const i = c.kind === 'pulse' ? a.found.pulses.find(p => p.t0 === t) : null;
    const half = i ? i.len : Math.max(0.005, a.rowDur * 10);
    if (a.tab === 0) hold.value = true;
    mainSel.value = { tab: a.tab, t0: i ? t : t - half, t1: i ? i.t1 : t + half, o: originOf(a.tab) };
    toolSel.value = 'main';
    if (a.tab) showSpan(a.tab, t - half * 10, t + half * 10);
    return;
  }
}
const canGo = () => { const a = checked.value; return !!a && outcomes(a).some(({ c, o }) => o.result === 'fail' && failTime(c, a) !== null); };

/** The report as one HTML file. */
export function reportHtml(): string {
  const a = checked.value, list = outcomes(a), s = summary(list.map(x => x.o.result));
  const esc = (x: string) => x.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
  const lost = measured(a).lost, cap = a?.tab ? tabs.peek().find(t => t.id === a.tab)?.cap : null;
  const says = a && readingsText(a.tab ? !!cap?.uncorrected : uncorrected.peek(), loadOnly.peek() && (!a.tab || cap?.source) ? loadCap.peek() : null);
  const row = list.map(({ c, o }) => `<tr><td>${esc(checkName(c))}</td><td>${esc(limitText(c))}</td><td>${esc(valueText(c.kind, o.value))}</td><td class="${o.result}">${WORD[o.result]}</td><td>${esc(o.why)}</td></tr>`).join('');
  return `<!doctype html><html lang="en"><head><meta charset="utf-8"><title>Check report</title><style>
body{font:14px/1.5 system-ui,sans-serif;margin:32px;color:#111}h1{font-size:20px;margin:0 0 4px}p{margin:0 0 16px;color:#555}
table{border-collapse:collapse;min-width:520px}td,th{border-bottom:1px solid #ccc;padding:6px 14px 6px 0;text-align:left}
.pass{color:#137333;font-weight:700}.fail{color:#c5221f;font-weight:700}.unknown{color:#a05a00;font-weight:700}
</style></head><body><h1 class="${s.result}">${esc(s.text)}</h1>
<p>${esc([device(), spanText(), when(Date.now())].filter(Boolean).join(' · '))}${says ? `<br>${says}.` : ''}${lost ? `<br>${nSamples(lost)} lost.` : ''}</p>
<table><tr><th>Check</th><th>Limit</th><th>Measured</th><th>Result</th><th></th></tr>${row}</table></body></html>\n`;
}
async function exportReport() {
  try {
    const n = await saveBytes(new TextEncoder().encode(reportHtml()), 'check-report.html', { name: 'HTML report', ext: 'html' });
    if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' });
  } catch (e) { showToast(`Report not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
}

/** One check being added (id 0) or changed. */
function Editor({ c, onDone }: { c: Check; onDone: () => void }) {
  const [kind, setKind] = useState<CheckKind>(c.kind);
  const a = checked.value, pulses = a ? namesOf(a) : [];
  const field = useRef<HTMLInputElement>(null);
  useEffect(() => { field.current?.focus(); field.current?.select(); }, []);
  const [pulse, setPulse] = useState(c.pulse ?? pulses[0] ?? '');
  const u = kindOf(kind).unit;
  const [txt, setTxt] = useState(c.id ? String(+(c.limit * SCALE[u]).toPrecision(6)) : ''), [bad, setBad] = useState(false);
  const keep = () => {
    const v = numIn(txt, UNIT[u]) / SCALE[u];
    if (!isFinite(v) || v < 0 || (kind === 'pulse' && !pulse)) { setBad(true); return; }
    const next = { kind, limit: v, pulse: kind === 'pulse' ? pulse : undefined };
    if (c.id) editCheck({ id: c.id, ...next }); else addCheck(next);
    refreshAnalysis(true); onDone();
  };
  return (
    <div class="checkhead editor" onKeyDown={e => { if (e.key === 'Enter') keep(); if (e.key === 'Escape') onDone(); }}>
      <select value={kind} aria-label="Check" onChange={e => { setKind((e.target as HTMLSelectElement).value as CheckKind); setTxt(''); }}>
        {KINDS.map(k => <option key={k.id} value={k.id}>{k.label}</option>)}
      </select>
      {kind === 'pulse' && <select value={pulse} aria-label="Pulse" onChange={e => setPulse((e.target as HTMLSelectElement).value)}>
        {!pulses.length && !pulse && <option value="">No pulse found</option>}
        {[...new Set([pulse, ...pulses].filter(Boolean))].map(n => <option key={n} value={n}>{n}</option>)}
      </select>}
      <span class="mut">{kindOf(kind).max ? 'Max' : 'Min'}</span>
      <span class={`fld ${bad ? 'bad' : ''}`}><input value={txt} ref={field} aria-label="Limit" onInput={e => { setTxt((e.target as HTMLInputElement).value); setBad(false); }} /><u>{UNIT[u]}</u></span>
      <span class="sp"></span>
      {c.id > 0 && <button class="btn2 sm" onClick={() => { removeCheck(c.id); onDone(); }}>Remove</button>}
      <button class="btn2 sm" onClick={onDone}>Cancel</button>
      <button class="btn2 sm pri" onClick={keep}>{c.id ? 'Save' : 'Add'}</button>
    </div>
  );
}

export function ChecksPanel() {
  const [edit, setEdit] = useState<Check | null>(null);
  useEffect(() => { wanted.value = true; refreshAnalysis(true); return () => { wanted.value = false; }; }, []);
  const list = outcomes(checked.value), s = summary(list.map(x => x.o.result));
  return (
    <div class="checks">
      {edit ? <Editor key={edit.id} c={edit} onDone={() => setEdit(null)} />
        : <div class="checkhead">
          {checks.value.length > 0 && <b class={`sum ${s.result}`}>{s.text}</b>}<span class="mut">{device()}</span>
          {checked.value && checked.value.tab !== 0 && <span class="mut">Whole recording</span>}
          <span class="sp"></span>
          <button class="btn2 sm" disabled={!canGo()} title={canGo() ? undefined : 'No failed check.'} onClick={goToFail}>Go to fail</button>
          <button class="btn2 sm" onClick={() => setEdit({ id: 0, kind: 'peak', limit: 0 })}>Add check</button>
          <button class="btn2 sm" disabled={!list.length} title={list.length ? undefined : 'Add a check first.'} onClick={() => void exportReport()}>Export report</button>
        </div>}
      <div class="ptable"><table class="dtbl"><thead><tr><th>Check</th><th>Limit</th><th>Measured</th><th>Result</th></tr></thead><tbody>
        {list.map(({ c, o }) => (
          <tr key={c.id} title="Click to change" onClick={() => setEdit(c)}>
            <td>{checkName(c)}</td><td>{limitText(c)}</td><td>{valueText(c.kind, o.value)}</td><td class={o.result} title={o.why || undefined}>{WORD[o.result]}</td>
          </tr>))}
        {!list.length && <tr><td colSpan={4} class="mut">No checks.</td></tr>}
      </tbody></table></div>
      <CheckActs />
    </div>
  );
}
