// Moving the plot on screen from the keys: pan, zoom, previous and next event. Works on the live plot and a recording.
import { activeTab, tabs } from '@/state/capture';
import { events, nowS, WIN_MAX, WIN_MIN } from '@/state/stream';
import { zoomAbout } from '@/state/plotmath';
import { faultLog } from '@/state/unit';
import { clampWin, hold, liveJump, win } from '@/state/view';
import { logMark, viewOf } from '@/state/sel';
import { rangeStep, step } from '@/state/navmath';
import { marksOf } from '@/state/marks';
import { reviewCursors } from './Review';
import { showSpan } from './SelTool';
import { showToast } from '@/state/ui';
import { pointerAt, type At } from '@/state/pointer';

/** Where the pointer is on a plot: its tab and the share of the width. Null when it is off the plot. */
export const pointer = { get at(): At | null { return pointerAt.peek(); }, set at(v: At | null) { pointerAt.value = v; } };

/** The tab whose plot is on screen, null for the sequence editor. */
export const plotTab = () => (activeTab.value === 0 || tabs.value.some(t => t.id === activeTab.value) ? activeTab.value : null);
const shown = (tab: number): [number, number] | null => {
  const j = tab === 0 ? liveJump.peek() : null;   // a key again before the last one is drawn
  return j ? [j.t1 - j.w, j.t1] : viewOf(tab);
};
function show(tab: number, a: number, b: number) {
  if (tab === 0) liveJump.value = { t1: Math.min(nowS(), Math.max(b, b - a)), w: b - a, pan: true };
  else { const c = tabs.peek().find(t => t.id === tab)!.cap, w = Math.min(b - a, c.t1 - c.t0), t0 = Math.max(c.t0, Math.min(a, c.t1 - w)); showSpan(tab, t0, t0 + w); }
}
/** Move by a share of the width. */
export function pan(by: number) {
  const tab = plotTab(), v = tab === null ? null : shown(tab); if (tab === null || !v) return;
  if (tab === 0 && by > 0 && !hold.peek()) return;
  const d = (v[1] - v[0]) * by; show(tab, v[0] + d, v[1] + d);
}
/** Window times `k`, about the pointer, else the middle. A live plot that follows stays at now. */
export function zoomBy(k: number) {
  const tab = plotTab(), v = tab === null ? null : shown(tab); if (tab === null || !v) return;
  if (tab === 0 && !hold.peek()) { win.value = clampWin(win.value * k); return; }
  show(tab, ...zoomAbout(v[0], v[1] - v[0], pointer.at?.tab === tab ? pointer.at.f : 0.5, k, tab === 0 ? WIN_MIN : leastOf(tabs.peek().find(t => t.id === tab)!.cap), WIN_MAX));
}
/** Shortest window of a recording: as the live plot, unless it holds no samples that near. */
export const leastOf = (cap: { finest: number }) => Math.max(WIN_MIN, 20 * cap.finest);
/** Another window length about the middle. A live plot that follows stays at now. */
export function setWindow(w: number) {
  const tab = plotTab(), v = tab === null ? null : shown(tab); if (tab === null || !v) return;
  if (tab === 0 && !hold.peek()) { win.value = clampWin(w); return; }
  show(tab, ...zoomAbout(v[0], v[1] - v[0], 0.5, w / (v[1] - v[0]), tab === 0 ? WIN_MIN : leastOf(tabs.peek().find(t => t.id === tab)!.cap), WIN_MAX));
}

const RN = ['LOW', 'MID', 'HIGH'];
let last: { tab: number; t: number } | null = null;
/** The nearest mark, trigger, range change or fault after or before where we are. */
function near(tab: number, t: number, dir: 1 | -1): { t: number; text: string; mark?: boolean } | null {
  const list: { t: number; text: string; mark?: boolean }[] = marksOf(tab).map(m => ({ t: m.t, text: m.text, mark: true }));
  if (tab === 0) {
    for (const e of events.peek()) if (e.kind === 'range' || e.kind === 'trigger') list.push(e);
    const now = nowS(), wall = Date.now();
    for (const f of faultLog.peek()) list.push({ t: f.cut?.t ?? now - (wall - f.at) / 1000, text: f.name });
  } else {
    const x = tabs.peek().find(q => q.id === tab)!, r = rangeStep(x.cap, t, dir);
    if (x.mark !== null) list.push({ t: x.mark, text: 'Trigger point' });
    if (r) list.push({ t: r.t, text: `Range ${RN[r.from]} to ${RN[r.to]}` });
  }
  return step(list, t, dir);
}
export function goEvent(dir: 1 | -1) {
  const tab = plotTab(), v = tab === null ? null : shown(tab); if (tab === null || !v) return;
  const from = last && last.tab === tab && last.t >= v[0] && last.t <= v[1] ? last.t : tab === 0 && !hold.peek() ? v[1] : (v[0] + v[1]) / 2;
  const e = near(tab, from, dir);
  if (!e) { showToast(dir > 0 ? 'No later event.' : 'No earlier event.', 1800); return; }
  last = { tab, t: e.t };
  logMark.value = e.mark ? null : { tab, t: e.t, text: e.text };
  const w = v[1] - v[0]; show(tab, e.t - w / 2, e.t + w / 2);
}

/** Where a new mark goes: under the pointer, else now in the live plot, else cursor A. */
export function markTime(): { tab: number; t: number } | null {
  const tab = plotTab(); if (tab === null) return null;
  const v = shown(tab), p = pointer.at;
  if (v && p?.tab === tab) return { tab, t: v[0] + p.f * (v[1] - v[0]) };
  if (tab === 0) return nowS() > 0 ? { tab, t: nowS() } : null;
  const A = reviewCursors.peek().id === tab ? reviewCursors.peek().c[0] : null;
  return A === null ? null : { tab, t: A };
}
