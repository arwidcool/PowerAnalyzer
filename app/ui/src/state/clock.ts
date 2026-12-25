// Seconds or time of day on the plot, one choice for every view, and the PC time of any moment of a tab.
import { signal } from '@preact/signals';
import { ClockLink, clockDigits, clockFull, clockText, firstWall } from './clocktext';
import { tabs, type Tab } from './capture';

const KEY = 'pa.clock', automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
export const clockOn = signal((() => { try { return !automated && localStorage.getItem(KEY) === '1'; } catch { return false; } })());
export function setClock(on: boolean) {
  clockOn.value = on;
  if (automated) return;
  try { localStorage.setItem(KEY, on ? '1' : '0'); } catch { /* session only */ }
}
/** Stream time of the link in use to PC time. Fed by the stream with every draw. */
export const liveClock = new ClockLink();
/** Local time for a file name: 20261223-114503. */
export const stamp = (d = new Date()) => { const p = (x: number) => String(x).padStart(2, '0'); return `${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}-${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}`; };
export const isoAt = (wall: number) => (isFinite(wall) ? new Date(wall).toISOString() : undefined);

/** PC time (ms) of a moment of a tab, NaN when it is not known. */
export const tabWall = (tab: Tab, t: number) => firstWall(tab.cap.header, tab.cap.name) + (t - tab.cap.t0) * 1000;
export function wallOf(id: number, t: number): number {
  if (id === 0) return liveClock.at(t);
  const tab = tabs.value.find(x => x.id === id);
  return tab ? tabWall(tab, t) : NaN;
}
/** Where a recording's seconds count from: its trigger, else its first sample. The plot, the cursors, the log and the CSV
 *  all use this one. */
export const zeroOf = (tab: Tab) => tab.mark ?? tab.cap.t0;

/** A time of a tab as shown now: time of day when that is on and known, else seconds. `dt`: the step it is read to. */
export function timeText(id: number, t: number, secs: (t: number) => string, dt = 1e-3): string {
  if (clockOn.value) { const w = wallOf(id, t); if (isFinite(w)) return clockText(w, clockDigits(dt)); }
  const tab = id ? tabs.value.find(x => x.id === id) : null;
  return secs(tab ? t - zeroOf(tab) : t);
}
/** What the plot needs for a clock axis, or undefined for seconds. */
export function plotClock(id: number, t0: number): number | undefined {
  if (!clockOn.value) return undefined;
  const w = wallOf(id, t0); return isFinite(w) ? w : undefined;
}
/** The time column of a CSV: seconds as on the axis, or date and time of day. `t0`: where a live part starts. */
export function csvTime(id: number, t0 = 0): { head: string; cell: (t: number) => string } {
  const tab = id ? tabs.value.find(x => x.id === id) : null, z = tab ? zeroOf(tab) : 0;
  const from = tab ? tab.cap.t0 : t0, w = wallOf(id, from);
  if (clockOn.value && isFinite(w)) return { head: 'Clock time', cell: t => clockFull(w, 7, t - from) };
  return { head: 'Time s', cell: t => String(+(t - z).toFixed(7)) };
}
/** Why the clock cannot be shown on a tab, or undefined. */
export const clockWhy = (id: number) => (id && !isFinite(wallOf(id, 0)) ? 'The file has no start time.' : undefined);
