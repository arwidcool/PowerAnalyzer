// Cursors and selection edges go to a nearby step of the current. On with the button, or while the key is held.
import { signal } from '@preact/signals';
import { coreEdge } from '@/engine/live/client';
import { tabs } from './capture';
import { SPS } from './stream';
import { findEdge } from './snapmath';
import { showToast } from './ui';

const KEY = 'pa.snap', automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
export const snapOn = signal((() => { try { return !automated && localStorage.getItem(KEY) === '1'; } catch { return false; } })());
export function setSnap(on: boolean, save = true) {
  snapOn.value = on;
  if (automated || !save) return;
  try { localStorage.setItem(KEY, on ? '1' : '0'); } catch { /* session only */ }
}
/** How near an edge must be, px. */
export const SNAP_PX = 10;
/** Most rows looked at each way in a recording, and most seconds in the live samples. */
const ROWS = 20_000, LIVE_S = 0.25;

/** Seconds per row a recording is read to when that is coarser than a sample. */
export const snapStep = (tab: number) => { const c = tabs.value.find(t => t.id === tab)?.cap; return c && c.rate < SPS ? 1 / c.rate : 0; };

function inRecording(id: number, t: number, tol: number): number {
  const c = tabs.peek().find(x => x.id === id)?.cap; if (!c) return t;
  const m = c.find(t), a = Math.max(0, m - ROWS, c.find(t - tol)), b = Math.min(c.n, m + ROWS, c.find(t + tol));
  const x = new Float64Array(Math.max(0, b - a));
  for (let i = a; i < b; i++) x[i - a] = c.gaps[i] ? NaN : c.a[i];
  const k = findEdge(x, m - a);
  return k < 0 ? t : c.t[a + k];
}

/** `put` gets the time to use for `t`. In the live view the answer takes a moment: the newest question wins. */
export function snapper(tab: number, put: (t: number) => void) {
  let busy = false, next: [number, number] | null = null;
  const run = (t: number, tol: number) => {
    busy = true;
    coreEdge(t, Math.min(tol, LIVE_S)).then(r => { if (r.gone) showToast('Raw samples gone. Not snapped.', 2500); return r.t ?? t; }, (e: Error) => { showToast(`Not snapped: ${e.message}`, 4000, { kind: 'error' }); return t; }).then(v => {
      busy = false;
      if (next) { const n = next; next = null; run(...n); } else put(v);
    });
  };
  return (t: number, tol: number) => {
    if (!snapOn.peek()) { next = null; put(t); return; }
    if (tab !== 0) { put(inRecording(tab, t, tol)); return; }
    if (busy) next = [t, tol]; else run(t, tol);
  };
}
