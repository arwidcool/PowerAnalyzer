// The stretch between two lines of a list, as the selection on the plot: the same for the Log tab and the Logic tab.
import { liveJump } from '@/state/view';
import { logMark, mainSel, originOf, viewOf } from '@/state/sel';
import { showSpan } from './SelTool';

/** Selects from one time to another. The plot moves only when an end is out of sight, and a live plot holds. */
export function selectStretch(tab: number, a: number, b: number) {
  const t0 = Math.min(a, b), t1 = Math.max(a, b), v = viewOf(tab);
  if (!(t1 > t0)) return;
  mainSel.value = { tab, t0, t1, o: originOf(tab) };
  logMark.value = null;
  if (!v || t0 < v[0] || t1 > v[1]) { const pad = (t1 - t0) * 0.1; showSpan(tab, Math.max(0, t0 - pad), t1 + pad); } else if (tab === 0) liveJump.value = { t1: v[1], w: v[1] - v[0], pan: true };
}
/** A line picked alone: a stretch picked before goes. */
export function dropStretch(tab: number) { if (mainSel.peek()?.tab === tab) mainSel.value = null; }
const EPS = 1e-9;
/** Whether a line at `t` lies in the selection being drawn. */
export const inStretch = (tab: number, t: number) => { const m = mainSel.value; return !!m && m.tab === tab && t >= m.t0 - EPS && t <= m.t1 + EPS; };
