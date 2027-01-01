// Measure dock tab (mockup 69): figures of current, voltage and power over the part shown or A to B, from raw samples.
import { signal } from '@preact/signals';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { ROWS, measOf, measRows, dutyLevel, DUTY_DEF, type RowId } from '@/state/labset';
import { cell, OUT, type Cell } from '@/state/meastext';
import { engx } from '@/state/formula';
import { useRun, type Span } from '@/state/lab';
import { statsFor } from '@/state/sel';
import { tableText } from '@/state/selmath';
import { copyText } from '@/state/clip';
import { showToast } from '@/state/ui';
import { sigFigs } from '@/state/units';
import type { Tab } from '@/state/capture';
import { numIn } from './format';
import { Notes } from './MathPanel';

const picking = signal(false);
/** The table as shown, for Copy. */
let shown: string[][] = [];
const HEAD = ['Current', 'Voltage', 'Power'];
const title = (id: RowId) => (id === 'duty' ? `Duty above ${engx(dutyLevel.value, 'A', 3).replace(/\.0+(?= )|(\.\d*?)0+(?= )/, '$1')}` : ROWS.find(r => r[0] === id)![1]);

export function measureRight(hasAB: boolean) {
  const ab = measOf.value === 'ab';
  return <>
    <span class="lab">Of</span><div class="seg sm">
      <button class={ab ? '' : 'on'} aria-pressed={!ab} onClick={() => (measOf.value = 'shown')}>Shown</button>
      <button class={ab ? 'on' : ''} aria-pressed={ab} disabled={!hasAB && !ab} title={hasAB ? undefined : 'Set A and B or draw a selection.'} onClick={() => (measOf.value = 'ab')}>A to B</button></div>
    <button class="btn2 sm" style="margin-left:6px" aria-expanded={picking.value} data-choose onClick={() => (picking.value = !picking.value)}>Choose</button>
    <button class="btn2 sm" onClick={async () => { if (!shown.length) return; showToast(await copyText(tableText(shown[0], shown.slice(1))) ? 'Table copied.' : 'Copy failed.', 2500, {}); }}>Copy</button>
  </>;
}

export function MeasurePanel({ span, tab, follow }: { span: () => Span | null; tab: Tab | null; follow: boolean }) {
  const duty = dutyLevel.value;
  const run = useRun('measure', tab, span, follow, `${duty}`, () => (span()
    ? { before: 0, make: () => ({ what: 'measure', levels: [duty, NaN, NaN] }) } : measOf.value === 'ab' ? 'Set A and B or draw a selection.' : 'No data.'));
  const r = run.res, ab = !!r && r.how !== 'shown';
  // Without raw samples the means and extremes still come from every sample, by way of the rows.
  const b = useMemo(() => (r && !r.raw ? statsFor(tab?.id ?? 0, r.t0, r.t1) : null), [r]);
  const cells = (id: RowId): Cell[] => [0, 1, 2].map(ch => {
    if (!r) return { s: '-', why: true };
    const s = b && [b.a, b.v, b.p][ch];
    return cell(id, ch, r.raw ? r.out.measure!.subarray(ch * OUT, (ch + 1) * OUT) : null, s && b!.n > 0 ? { mean: s[0], min: s[1], max: s[2] } : null, ab, sigFigs.value, r.dt);
  });
  const rows = ROWS.map(x => x[0]).filter(x => measRows.value.includes(x)).map(id => ({ id, name: title(id), c: cells(id) }));
  const head = [measOf.value === 'ab' ? (r?.how === 'sel' ? 'Selection' : 'A to B') : 'Shown part', ...HEAD];
  shown = [head, ...rows.map(x => [x.name, ...x.c.map(c => c.s)])];
  const first = rows.filter(x => ROWS.findIndex(q => q[0] === x.id) < 5), second = rows.filter(x => !first.includes(x));
  return (
    <div class="lab-meas">
      <Notes gone="Mean, min and max only. No raw samples." res={r} error={run.error} part={run.part} busy={run.busy} />
      <div class="mtabs">{[first, second].filter(t => t.length).map((t, i) => (
        <table key={i} class="dtbl"><thead><tr>{head.map(h => <th key={h}>{h}</th>)}</tr></thead>
          <tbody>{t.map(x => <tr key={x.id}><td>{x.name}</td>{x.c.map((c, k) => <td key={k} class={c.why ? 'mut' : ''}>{c.s}</td>)}</tr>)}</tbody></table>))}</div>
      {picking.value && <Choose />}
    </div>
  );
}

function Choose() {
  const box = useRef<HTMLDivElement>(null), on = measRows.value;
  const [txt, setTxt] = useState(String(+(dutyLevel.peek() * 1e3).toPrecision(6))), v = numIn(txt, 'mA') * 1e-3, bad = !(v > 0 && v <= 5);
  useEffect(() => {
    const doc = box.current!.ownerDocument;
    const down = (e: Event) => { const t = e.target as Element; if (!box.current?.contains(t) && !t.closest?.('[data-choose]')) picking.value = false; };
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); picking.value = false; } };
    doc.addEventListener('mousedown', down); doc.addEventListener('keydown', key, true);
    return () => { doc.removeEventListener('mousedown', down); doc.removeEventListener('keydown', key, true); };
  }, []);
  const flip = (id: RowId) => { const n = on.includes(id) ? on.filter(x => x !== id) : [...on, id]; if (n.length) measRows.value = n; };
  return <div ref={box} class="mchoose" role="dialog" aria-label="Rows">
    <div class="mc2">{ROWS.map(([id, name]) => <label key={id} class="chk"><i class={on.includes(id) ? 'on' : ''}>{on.includes(id) ? '✓' : ''}</i><input type="checkbox" checked={on.includes(id)} onChange={() => flip(id)} />{name}</label>)}</div>
    <div class="mclvl"><span>Duty above</span><span class={`fld ${bad ? 'bad' : ''}`} title={bad ? 'Between 0 and 5 A.' : undefined}><input aria-label="Duty level" value={txt} onInput={e => { const s = e.currentTarget.value, x = numIn(s, 'mA') * 1e-3; setTxt(s); if (x > 0 && x <= 5) dutyLevel.value = x; }} /><u>mA</u></span>
      <button class="btn2 xs" onClick={() => { measRows.value = ROWS.map(x => x[0]); dutyLevel.value = DUTY_DEF; setTxt('1'); }}>Default</button></div>
  </div>;
}
