// Selection toolbar (screen 58): length, mean, peak and charge of one selection with its actions, and the drag handles on
// selection edges. The card sits beside its selection, or above the plot when there is no room beside it, so it never
// covers it.
import { noneTip, spanOf } from '@/state/missing';
import { KIND_WHY, LOST, SKIPPED } from '@/state/gapkind';
import { winOf } from '@/state/popout';
import { useMemo } from 'preact/hooks';
import { frameTick, nowS } from '@/state/stream';
import { tabs, setView } from '@/state/capture';
import { sels, mainSel, toolSel, activeSel, saveMain, statsFor, batt, removeSel, selCount, clearSels } from '@/state/sel';
import { rowOf } from '@/state/selmath';
import { analysis, level, levelAuto, pickedGroup, pulsesUsed, refreshAnalysis } from '@/state/analysis';
import { hold, liveJump, showDock } from '@/state/view';
import { showToast } from '@/state/ui';
import { eng, span } from './format';
import { fmtQ, fmtE } from './Selections';
import type { Command } from './commands';
import { SNAP_PX, snapper } from '@/state/snap';
import { L as PL, R as PR } from './plot';
import { copyForIssue } from './issueImage';

export interface Spot { id: number | 'main'; tab: number; t0: number; t1: number; o: number }
export const spotOf = (id: number | 'main' | null): Spot | null => {
  if (id === 'main') { const m = mainSel.value; return m ? { id, ...m } : null; }
  const s = id === null ? undefined : sels.value.find(x => x.id === id);
  return s ? { id: s.id, tab: s.tab, t0: s.t0, t1: s.t1, o: s.o } : null;
};

/** Show t0 to t1 on the tab's plot. */
export function showSpan(tab: number, t0: number, t1: number) {
  if (tab === 0) { liveJump.value = { t1, w: t1 - t0 }; return; }
  const c = tabs.value.find(t => t.id === tab)?.cap; if (!c) return;
  const w = Math.min(c.t1 - c.t0, Math.max(t1 - t0, 20 / c.rate)), a = Math.max(c.t0, Math.min(t0, c.t1 - w));
  setView(tab, [a, a + w]);
}

/** Rows for a selection in the right-click menus. */
export function selCmds(id: number | 'main'): Command[] {
  const s = spotOf(id); if (!s) return [];
  const c = (k: string, label: string, run: () => void): Command => ({ id: 'sel.' + k, label, group: -1, run, menuPath: 'Plot/' + label });
  return [c('zoom', 'Zoom to selection', () => showSpan(s.tab, s.t0, s.t1)), ...(id === 'main' ? [c('save', 'Save selection', () => void saveMain())] : []),
    c('del', 'Delete selection', () => removeSel(id)), ...(selCount(s.tab) > 1 ? [c('delAll', 'Delete all selections', () => clearSels(s.tab))] : [])];
}

const fmt4 = (v: number) => String(+v.toPrecision(4));

function useAs(part: 'active' | 'sleep', s: Spot) {
  const r = rowOf(statsFor(s.tab, s.t0, s.t1));
  if (!isFinite(r.meanI) || !(r.dur > 0)) { showToast('No data in the selection.', 3000); return; }
  batt.value = part === 'active' ? { ...batt.value, activeA: fmt4(r.charge / r.dur * 1e3), activeT: fmt4(r.dur * 1e3) } : { ...batt.value, sleepA: fmt4(r.charge / r.dur * 1e6), sleepT: fmt4(r.dur) };
  showToast(part === 'active' ? 'Set as Active.' : 'Set as Sleep.', 1500, { kind: 'ok' });
}

/** Pulses tab with the pulse type of this selection picked. */
function findSimilar(s: Spot) {
  const st = statsFor(s.tab, s.t0, s.t1);
  if (!st || !(st.n > 0)) { showToast('No data in the selection.', 3000); return; }
  pulsesUsed.value = true; showDock('Pulses');
  const look = () => {
    refreshAnalysis(true);
    let best = -1, most = 0;
    for (const p of analysis.value?.found.pulses ?? []) {
      const o = Math.min(p.t1, s.t1) - Math.max(p.t0, s.t0);
      if (p.group >= 0 && o > most && p.t0 >= s.t0 - p.len / 2 && p.t1 <= s.t1 + p.len / 2) { most = o; best = p.group; }
    }
    return best;
  };
  let best = look();
  // The level in use does not part this pulse from what is beside it: half way between the selection's lowest and highest.
  if (best < 0 && st.a[2] > st.a[1]) { levelAuto.value = false; level.value = Math.max(2e-6, (Math.max(0, st.a[1]) + st.a[2]) / 2); best = look(); }
  if (best < 0) showToast('No whole pulse in the selection.', 3000);
  else pickedGroup.value = best;
}

const END_TIP = 'Mean of 1 ms';
/** Voltage at both ends: the mean of the first and the last ms, longer where the history is coarser. */
function endVolts(s: Spot): [number, number] {
  const at = (first: boolean) => {
    for (const e of [1e-3, 1e-2, 0.1, 1]) {
      const l = Math.min(e, s.t1 - s.t0), v = first ? statsFor(s.tab, s.t0, s.t0 + l) : statsFor(s.tab, s.t1 - l, s.t1);
      if (v && v.n > 0 && isFinite(v.v[0])) return v.v[0];
    }
    return NaN;
  };
  return [at(true), at(false)];
}

export function SelCard({ cv, tab, t0, t1 }: { cv: HTMLCanvasElement; tab: number; t0: number; t1: number }) {
  const s = spotOf(toolSel.value);
  const q = Math.floor(frameTick.value / 15);
  const st = useMemo(() => (s ? statsFor(s.tab, s.t0, s.t1) : null), [s?.tab, s?.t0, s?.t1, tab === 0 ? q : 0]);
  const ends = useMemo(() => (s ? endVolts(s) : [NaN, NaN]), [s?.tab, s?.t0, s?.t1, tab === 0 ? q : 0]);
  if (!s || s.tab !== tab || !(s.t1 > t0 && s.t0 < t1) || !st) return null;
  const r = rowOf(st), rect = cv.getBoundingClientRect(), pw = rect.width - PL - PR;
  const x = (t: number) => rect.left + PL + Math.min(1, Math.max(0, (t - t0) / (t1 - t0))) * pw;
  const A = x(s.t0), B = x(s.t1), W = 800, H = 104, gap = 14;
  let left: number, top = Math.max(rect.top, cv.closest('.plot')?.getBoundingClientRect().top ?? rect.top) + 34;
  if (B + gap + W <= rect.right) left = B + gap;
  else if (A - gap - W >= rect.left) left = A - gap - W;
  else { left = Math.max(8, Math.min(winOf(cv).innerWidth - W - 8, (A + B) / 2 - W / 2)); top = rect.top - H - 4; }
  const item = (k: string, v: string, tip?: string) => <div title={tip}><small>{k}</small><b>{v}</b></div>;
  const isMain = s.id === 'main';
  const forIssue = () => {
    const rows: [string, string][] = [['Length', span(s.t1 - s.t0)], ['Mean current', eng(r.meanI, 'A', 4, r.fine)], ['Peak current', eng(r.maxI, 'A', 4, r.fine)], ['Lowest current', eng(r.minI, 'A', 4, r.fine)],
      ['Start voltage', eng(ends[0], 'V', 5)], ['End voltage', eng(ends[1], 'V', 5)], ['Average voltage', eng(r.meanV, 'V', 5)], ['Charge', fmtQ(r.charge)], ['Energy', fmtE(r.energy)]];
    if (st.lost > 0) rows.push(['Missing', spanOf(st.lost)]);
    if (st.skipped > 0) rows.push(['Skipped', spanOf(st.skipped)]);
    void copyForIssue(rows, cv, t0, t1, s.t0, s.t1);
  };
  return (
    <div class="seltool" role="toolbar" aria-label="Selection" style={`left:${Math.round(left)}px;top:${Math.round(Math.max(4, top))}px;width:${W}px`}
      onPointerDown={e => e.stopPropagation()} onWheel={e => e.stopPropagation()} onDblClick={e => e.stopPropagation()}>
      <div class="vals">{item('Length', span(s.t1 - s.t0), noneTip(st))}{item('Mean', eng(r.meanI, 'A', 4, r.fine))}{item('Start voltage', eng(ends[0], 'V', 5), END_TIP)}{item('End voltage', eng(ends[1], 'V', 5), END_TIP)}{item('Average voltage', eng(r.meanV, 'V', 5))}{item('Peak', eng(r.maxI, 'A', 4, r.fine))}{item('Charge', fmtQ(r.charge))}
        {st.lost > 0 && <div class="lost" title={KIND_WHY[LOST]}><small>Missing</small><b>{spanOf(st.lost)}</b></div>}
        {!st.lost && st.skipped > 0 && <div class="skip" title={KIND_WHY[SKIPPED]}><small>Skipped</small><b>{spanOf(st.skipped)}</b></div>}
        <button class="x" title={isMain ? 'Delete' : 'Close'} aria-label={isMain ? 'Delete' : 'Close'} onClick={() => { if (isMain) removeSel('main'); else toolSel.value = null; }}>×</button></div>
      <div class="acts">
        <button class="btn2 sm go" disabled={!isMain} title={isMain ? 'Save the selection' : 'Saved.'} onClick={() => saveMain()}>Save</button>
        <button class="btn2 sm" onClick={() => showSpan(s.tab, s.t0, s.t1)}>Zoom</button>
        <button class="btn2 sm" onClick={() => useAs('active', s)}>Use as Active</button>
        <button class="btn2 sm" onClick={() => useAs('sleep', s)}>Use as Sleep</button>
        <button class="btn2 sm" onClick={() => findSimilar(s)}>Find similar</button>
        <button class="btn2 sm" title="Figures as a table for a bug report" onClick={forIssue}>Copy for issue</button>
        <button class="btn2 sm del" title="Delete the selection" onClick={() => removeSel(s.id)}>Delete</button>
      </div>
    </div>
  );
}

/** Drag an edge of a selection. A live view holds so the times stay under the pointer. */
export function dragEdge(e: PointerEvent, cv: HTMLCanvasElement, id: number | 'main', side: 0 | 1, t0v: number, t1v: number) {
  e.preventDefault(); e.stopPropagation();
  const s = spotOf(id); if (!s) return;
  if (s.tab === 0) hold.value = true;
  toolSel.value = id; if (id !== 'main') activeSel.value = id;
  const rect = cv.getBoundingClientRect(), pw = rect.width - PL - PR;
  const cap = s.tab ? tabs.value.find(t => t.id === s.tab)?.cap : null;
  const lo = cap ? cap.t0 : 0, hi = cap ? cap.t1 : nowS();
  const other = side === 0 ? s.t1 : s.t0;
  const snap = snapper(s.tab, t => {
    const a = Math.min(t, other), b = Math.max(t, other);
    if (!(b > a)) return;
    if (id === 'main') { const m = mainSel.peek(); if (m) mainSel.value = { ...m, t0: a, t1: b }; }
    else sels.value = sels.value.map(x => (x.id === id ? { ...x, t0: a, t1: b } : x));
  });
  const mv = (m: PointerEvent) => snap(Math.max(lo, Math.min(hi, t0v + (m.clientX - rect.left - PL) / pw * (t1v - t0v))), SNAP_PX * (t1v - t0v) / pw);
  const up = () => { removeEventListener('pointermove', mv); removeEventListener('pointerup', up); };
  addEventListener('pointermove', mv); addEventListener('pointerup', up);
}
