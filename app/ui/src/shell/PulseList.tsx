// Pulses tab, Each: one row for every pulse in view.
import { signal } from '@preact/signals';
import { useMemo } from 'preact/hooks';
import { namesOf, type Analysis } from '@/state/analysis';
import { pulseCsv, pulseRows, sortRows, type PCol } from '@/state/pulselist';
import type { Pulse } from '@/state/pulses';
import { mainSel } from '@/state/sel';
import { tabs } from '@/state/capture';
import { SPS } from '@/state/stream';
import { saveBytes } from '@/link/desktop';
import { showToast } from '@/state/ui';
import { eng } from './format';
import { fmtQ } from './Selections';
import { colorOf } from './Budget';
import { VList } from './LogicParts';

const COLS: [PCol, string][] = [['n', 'Pulse'], ['start', 'Start'], ['type', 'Type'], ['len', 'Length'], ['peak', 'Peak'], ['mean', 'Mean'], ['q', 'Charge'], ['rest', 'Rest before']];
const originFor = (a: Analysis) => (a.tab ? tabs.peek().find(t => t.id === a.tab)?.cap.t0 ?? 0 : 0);
export const rowsOf = (a: Analysis) => pulseRows(a.found.pulses, a.rows, namesOf(a), originFor(a), SPS);

/** Kept while the list is away, as when the view has no pulse for a moment. */
const order = signal<{ by: PCol; down: boolean }>({ by: 'n', down: false });

export function PulseList({ a, onPick }: { a: Analysis; onPick: (p: Pulse) => void }) {
  const { by, down } = order.value;
  const list = useMemo(() => sortRows(rowsOf(a), by, down), [a, by, down]), m = mainSel.value;
  const s = (v: number) => (isFinite(v) ? eng(v, 's', 4) : '-');
  const on = (p: Pulse) => !!m && m.tab === a.tab && (m.t0 + m.t1) / 2 >= p.t0 && (m.t0 + m.t1) / 2 <= p.t1;
  return (
    <div class="plist" role="table" aria-label="Every pulse">
      <div class="prow ph" role="row">{COLS.map(([c, n]) => <button key={c} aria-pressed={by === c}
        class={by === c ? (down ? 'dn' : 'up') : ''} onClick={() => (order.value = { by: c, down: by === c ? !down : c !== 'n' && c !== 'start' && c !== 'type' })}>{n}</button>)}</div>
      <VList n={list.length} h={26} row={i => { const r = list[i]; return (
        <div key={r.n} role="row" class={`prow ${on(r.p) ? 'on' : ''}`} onClick={() => onPick(r.p)}>
          <span><i class="sw3" style={`background:${r.p.cut ? 'var(--faint)' : colorOf(r.p.group)}`}></i>{r.n}{r.lost > 0 && <em class="lostmk">{r.lost} lost</em>}</span>
          <span>{r.start.toFixed(4)} s</span><span>{r.type}</span><span>{s(r.len)}</span><span>{eng(r.peak, 'A', 4, a.stats?.fine)}</span><span>{eng(r.mean, 'A', 4, a.stats?.fine)}</span><span>{fmtQ(r.q)}</span><span>{s(r.rest)}</span>
        </div>); }} />
    </div>
  );
}
export async function savePulses(a: Analysis) {
  try { const n = await saveBytes(new TextEncoder().encode(pulseCsv(rowsOf(a))), 'pulses.csv', { name: 'CSV', ext: 'csv' }); if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' }); }
  catch (e) { showToast(`Not saved: ${(e as Error).message}`, 6000, { kind: 'error' }); }
}
