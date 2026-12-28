// Marks dock tab: the figures between marks, from every raw sample of each stretch (state/sel.ts statsFor).
import { useMemo } from 'preact/hooks';
import { tabs, activeTab } from '@/state/capture';
import { link } from '@/state/stream';
import { marks, marksOf } from '@/state/marks';
import { markSpans } from '@/state/markmath';
import { statsFor, unitsAh } from '@/state/sel';
import { COLS, rowOf, tableText, type ColId } from '@/state/selmath';
import { noneTip } from '@/state/missing';
import { copyText } from '@/state/clip';
import { showToast } from '@/state/ui';
import { saveBytes } from '@/link/desktop';
import { LossMarks } from './LossMarks';
import { cell } from './Selections';
import { selectStretch, inStretch } from './stretch';

const SHOWN: [ColId, string][] = [['dur', 'Time'], ['charge', 'Charge'], ['energy', 'Energy'], ['meanI', 'Mean'], ['maxI', 'Peak']];
const HEAD = ['From', 'To', ...SHOWN.map(c => c[1])];

export function MarksPanel() {
  const tab = activeTab.value, cap = tabs.value.find(t => t.id === tab)?.cap, l = link.value, ah = unitsAh.value;
  const rows = useMemo(() => markSpans(marksOf(tab)).map(s => {
    const st = statsFor(tab, s.t0, s.t1), r = rowOf(st);
    return { ...s, st, cells: SHOWN.map(([id]) => cell(COLS.find(c => c.id === id)!, r, ah)) };
  }), [tab, marks.value, cap, cap?.n, l, ah]);
  const n = marksOf(tab).length;
  const table = () => rows.map(r => [r.from, r.to, ...r.cells]);
  const copy = () => void copyText(tableText(HEAD, table())).then(ok => ok && showToast('Table copied.', 1500, { kind: 'ok' }));
  const csv = async () => {
    const q = (s: string) => (/[",\n]/.test(s) ? `"${s.replace(/"/g, '""')}"` : s);
    try {
      const name = await saveBytes(new TextEncoder().encode([HEAD, ...table()].map(r => r.map(q).join(',')).join('\n') + '\n'), 'marks.csv', { name: 'CSV', ext: 'csv' });
      if (name) showToast(`Saved ${name.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' });
    } catch (e) { showToast(`CSV not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
  };
  return (
    <div class="checks">
      <div class="checkhead">
        <span class="mut">{n === 1 ? '1 mark' : `${n} marks`}</span><span class="sp"></span>
        <button class="btn2 sm" disabled={!rows.length} onClick={() => void csv()}>Export CSV</button>
        <button class="btn2 sm" disabled={!rows.length} onClick={copy}>Copy</button>
      </div>
      <div class="ptable"><table class="dtbl"><thead><tr>{HEAD.map((h, i) => <th key={h} style={i < 2 ? 'text-align:left' : undefined}>{h}</th>)}</tr></thead><tbody>
        {rows.map(r => (
          <tr key={r.key} class={inStretch(tab, r.t0) && inStretch(tab, r.t1) ? 'on' : ''} title={noneTip(r.st) ?? 'Select this time'} onClick={() => selectStretch(tab, r.t0, r.t1)}>
            <td>{r.all ? 'All: ' : ''}{r.from}<LossMarks s={r.st} /></td><td style="text-align:left">{r.to}</td>
            {r.cells.map((c, i) => <td key={i}>{c}</td>)}
          </tr>))}
        {!rows.length && <tr><td colSpan={HEAD.length} class="mut">Press M on the plot to add two marks.</td></tr>}
      </tbody></table></div>
    </div>
  );
}
