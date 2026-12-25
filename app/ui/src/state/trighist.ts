// Trigger history: every capture of the trigger with its figures, oldest first. A picked one opens in a tab of its own,
// new ones then only join the list until Newest.
import { signal } from '@preact/signals';
import { activeTab, addTab, closeTab, newCapture, tabs, type Capture } from './capture';
import { quiet } from './history';
import { breather } from '@/engine/hist';
import { COLS, KEEPS, keepHits, toTrace, type Hit } from './trigmath';
import type { SpanFig } from '@/engine/live/protocol';

const KEY = 'pa.trigKeep';
export const hits = signal<Hit[]>([]);
/** Captures dropped to stay within the number kept. */
export const dropped = signal(0);
export const keepN = signal((() => { const n = Number(localStorage.getItem(KEY)); return KEEPS.includes(n) ? n : 50; })());
/** The one looked at, null: the newest as it comes. */
export const picked = signal<number | null>(null);
let nextId = 1, histTab = 0, run = 0;

function trim(l: Hit[]) { const k = keepHits(l, keepN.peek()); dropped.value += l.length - k.length; hits.value = k; }
export function setKeep(n: number) { keepN.value = n; try { localStorage.setItem(KEY, String(n)); } catch { /* storage off */ } trim(hits.peek()); }

export function addHit(cap: Capture, x: { at: Date; t: number; t0: number; t1: number; why: string; forced: boolean; start: number }, f: SpanFig | null) {
  if (!cap.source) return;
  const c = cap.cols(x.t0, x.t1, COLS);
  trim([...hits.peek(), { ...x, id: nextId++, mean: f?.a[0] ?? NaN, peak: f?.a[2] ?? NaN, charge: f ? f.q : NaN, vlow: f?.v[1] ?? NaN, lost: f?.lost ?? NaN, fine: f?.fine ?? -1,
    a: toTrace(c.amps), v: toTrace(c.volts), file: cap.source }]);
}

/** Open a capture of the list at the same part around its trigger as the one shown before. */
export async function pickHit(h: Hit) {
  const my = ++run;
  picked.value = h.id;
  const old = tabs.peek().find(t => t.id === histTab), was = old && old.mark !== null ? [old.view[0] - old.mark, old.view[1] - old.mark] : null;
  const cap = await newCapture(`trig-${h.at.toTimeString().slice(0, 8).replace(/:/g, '')}-${h.id}`, h.file.size), rest = breather(), r = h.file.stream().getReader();
  cap.align = () => h.start;
  for (;;) { const { done, value } = await r.read(); if (done) break; cap.push(value); await rest(); }
  cap.end(); cap.source = h.file;
  if (my !== run) return; // another was picked meanwhile
  quiet(() => {
    if (histTab) closeTab(histTab);
    const v: [number, number] = was && h.t + was[1] > h.t0 && h.t + was[0] < h.t1 ? [h.t + was[0], h.t + was[1]] : [h.t0, h.t1];
    histTab = addTab(cap, v, h.t);
  });
}
/** The one before or after the picked one. */
export function stepHit(dir: 1 | -1) {
  const l = hits.peek(); if (!l.length) return;
  const i = l.findIndex(h => h.id === picked.peek()), k = i < 0 ? l.length - 1 + (dir < 0 && l.length > 1 ? -1 : 0) : Math.min(l.length - 1, Math.max(0, i + dir));
  if (l[k].id !== picked.peek()) void pickHit(l[k]);
}
/** Back to showing each new capture. */
export function followHits(show: number) {
  run++; picked.value = null;
  quiet(() => { if (histTab) closeTab(histTab); histTab = 0; if (tabs.peek().some(t => t.id === show)) activeTab.value = show; });
}
export function clearHits(show: number) { followHits(show); hits.value = []; dropped.value = 0; }
