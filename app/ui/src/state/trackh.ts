// Track heights (mockup screen 53). Each shown plot track has a weight; its height is its share of the plot, never
// below `minPx`. S, M and L set a weight, dragging the line between two tracks moves weight from one to the other.
// When the tracks cannot all fit at `minPx` the plot scrolls. Saved in localStorage "pa.trackh".
import { signal, effect } from '@preact/signals';

export type TrackKey = 'I' | 'V' | 'P';
export const SIZES = ['S', 'M', 'L'] as const;
export type SizeId = typeof SIZES[number];
export const SIZE_W: Record<SizeId, number> = { S: 0.6, M: 1, L: 1.6 };
export const MIN_PX_DEFAULT = 80, MIN_PX_MIN = 40, MIN_PX_MAX = 400;
export const W_DEFAULT: Record<TrackKey, number> = { I: SIZE_W.L, V: SIZE_W.M, P: SIZE_W.M };

const KEY = 'pa.trackh';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function load(): Record<string, unknown> {
  if (automated || typeof localStorage === 'undefined') return {};
  try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; }
}
const s0 = load();
const okW = (x: unknown): x is number => typeof x === 'number' && isFinite(x) && x > 0.05 && x < 50;
const w0 = (s0.w ?? {}) as Record<string, unknown>;
export const weights = signal<Record<TrackKey, number>>({ I: okW(w0.I) ? w0.I : W_DEFAULT.I, V: okW(w0.V) ? w0.V : W_DEFAULT.V, P: okW(w0.P) ? w0.P : W_DEFAULT.P });
export const clampMin = (n: number) => Math.min(MIN_PX_MAX, Math.max(MIN_PX_MIN, Math.round(n)));
export const minPx = signal<number>(typeof s0.min === 'number' ? clampMin(s0.min) : MIN_PX_DEFAULT);
export const tracksOpen = signal(false);
/** The RANGE strip: shown, and its size. */
export const RANGE_PX: Record<SizeId, number> = { S: 12, M: 20, L: 32 };
export const rangeOn = signal<boolean>(s0.rangeOn !== false);
/** The strip of the logic port. */
export const busOn = signal<boolean>(s0.busOn !== false);
export const rangeSize = signal<SizeId>(SIZES.includes(s0.range as SizeId) ? s0.range as SizeId : 'S');

/** The size letter a weight stands for, or null for a dragged height. */
export const sizeOf = (w: number): SizeId | null => SIZES.find(s => Math.abs(SIZE_W[s] - w) < 1e-6) ?? null;
export const setSize = (k: TrackKey, s: SizeId) => { weights.value = { ...weights.value, [k]: SIZE_W[s] }; };
export const resetHeights = () => { weights.value = { ...W_DEFAULT }; minPx.value = MIN_PX_DEFAULT; rangeSize.value = 'S'; };

/** Move the line between two tracks by `dy` px: the upper one grows by dy, the lower shrinks by dy, neither below
 *  `minPx`. `ppw` is the pixels one unit of weight has now. Returns the two new weights. */
export function dragPair(wa: number, wb: number, dy: number, ppw: number, min: number): [number, number] {
  const lo = min / ppw, tot = wa + wb;
  const na = Math.min(tot - lo, Math.max(lo, wa + dy / ppw));
  return [na, tot - na];
}

/** Plot height the tracks need so each is at least `min` px at its weight: the plot's fixed parts plus the heights.
 *  `viewH` is the room there is. The result is `viewH` or more (then the plot scrolls). `fixed` is the pixels that are
 *  not track bodies (headers, gaps, axis). */
export function plotNeed(viewH: number, fixed: number, ws: number[], min: number): { height: number; ppw: number } {
  const tot = ws.reduce((s, w) => s + w, 0);
  if (!(tot > 0)) return { height: viewH, ppw: 1 };
  const ppw = Math.max((viewH - fixed) / tot, ...ws.map(w => min / w));
  return { height: Math.max(viewH, fixed + ppw * tot), ppw };
}

/** The lowest track in use. The default gives way in a small window, down to MIN_PX_MIN, before the plot scrolls. One
 *  that was typed stays. */
export function floorPx(viewH: number, fixed: number, ws: number[], min: number): number {
  const tot = ws.reduce((s, w) => s + w, 0);
  return min !== MIN_PX_DEFAULT || !(tot > 0) ? min : Math.max(MIN_PX_MIN, Math.min(min, Math.floor((viewH - fixed) / tot * Math.min(...ws))));
}

effect(() => {
  if (automated) return;
  try { localStorage.setItem(KEY, JSON.stringify({ w: weights.value, min: minPx.value, rangeOn: rangeOn.value, busOn: busOn.value, range: rangeSize.value })); } catch { /* session only */ }
});
