// Y scale of each track: Fit, Fixed or Max hold. Saved in localStorage "pa.yscale", with the rest of the layout.
import { signal, computed, effect } from '@preact/signals';
import { grow, atLeast, type Range, type YMode, type YTrack } from './ymath';
import type { TrackId } from './view';
import { AXIS_ENDS, axisInside } from './plotmath';

const KEY = 'pa.yscale', TRACKS: TrackId[] = ['I', 'V', 'P'];
export type YScale = Record<TrackId, YTrack>;
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
const FIT = (): YScale => ({ I: { mode: 'fit', lo: null, hi: null }, V: { mode: 'fit', lo: null, hi: null }, P: { mode: 'fit', lo: null, hi: null } });
function read(txt: string | null | undefined): YScale {
  const out = FIT();
  let s: Record<string, Partial<YTrack>> = {};
  try { s = JSON.parse(txt || '{}') || {}; } catch { return out; }
  for (const k of TRACKS) {
    const t = s[k]; if (!t) continue;
    const ok = typeof t.lo === 'number' && typeof t.hi === 'number' && t.lo < t.hi;
    if (ok) { out[k].lo = t.lo!; out[k].hi = t.hi!; }
    if (t.mode === 'max' || (t.mode === 'fixed' && ok)) out[k].mode = t.mode;
  }
  return out;
}
export const yScale = signal<YScale>(automated ? FIT() : read(localStorage.getItem(KEY)));
export function applyYScale(s: Record<string, string>) { yScale.value = read(s[KEY]); }
effect(() => { const v = JSON.stringify(yScale.value); if (!automated) try { localStorage.setItem(KEY, v); } catch { /* session only */ } });

export const yOpen = signal(false);
/** The range each track was last drawn with: where Fixed starts. */
export const yShown: Partial<Record<TrackId, Range>> = {};
const held = new Map<string, Range>(), gen = signal(0);
/** Everything here the drawn plot depends on. */
export const yKey = computed(() => `${JSON.stringify(yScale.value)}${gen.value}`);
export const allFit = computed(() => TRACKS.every(k => yScale.value[k].mode === 'fit'));
export const anyHold = computed(() => TRACKS.some(k => yScale.value[k].mode === 'max'));

/** Fixed limits a log axis cannot show: the track fits until they are changed. */
export const logRefuses = (k: TrackId, log: boolean) => log && k === 'I' && yScale.value.I.mode === 'fixed' && !(yScale.value.I.lo! > 0);
export const isFixed = (k: TrackId, log = false) => yScale.value[k].mode === 'fixed' && !logRefuses(k, log);

/** The range to draw a track of `tab` with. `fit` gives the range that fits its data. */
export function yRange(tab: number, k: TrackId, log: boolean, fit: () => Range): Range {
  const s = yScale.value[k], min = (r: Range): Range => (k === 'I' ? atLeast(r, log) : r);
  if (isFixed(k, log)) return min([s.lo!, s.hi!]);
  const want = min(fit());
  if (s.mode !== 'max') return k === 'I' && !log && want[0] < AXIS_ENDS.I[0] && want[1] > 0 ? [AXIS_ENDS.I[0], want[1]] : want;
  const id = `${tab}|${k}|${log}`, r = grow(held.get(id), want);
  held.set(id, r);
  return r;
}
const forget = (k?: TrackId) => { for (const id of [...held.keys()]) if (!k || id.split('|')[1] === k) held.delete(id); gen.value++; };
export const clearHold = () => forget();
export function setMode(k: TrackId, mode: YMode, start?: Range) {
  if (mode === 'max') forget(k);
  const t = yScale.value[k];
  yScale.value = { ...yScale.value, [k]: { ...t, mode, ...(mode === 'fixed' && start ? { lo: start[0], hi: start[1] } : {}) } };
}
export const setLimits = (k: TrackId, lo: number, hi: number, move = false) => { [lo, hi] = axisInside(k, [lo, hi], move); yScale.value = { ...yScale.value, [k]: { mode: 'fixed', lo, hi } }; };
export function fitAll() {
  const s = yScale.value; held.clear(); gen.value++;
  yScale.value = { I: { ...s.I, mode: 'fit' }, V: { ...s.V, mode: 'fit' }, P: { ...s.P, mode: 'fit' } };
}
/** The Fit Y command: fits every track, or shows the full range of the unit when all fit already. */
export function toggleFit() {
  if (!allFit.value) { fitAll(); return; }
  yScale.value = { I: { mode: 'fixed', lo: 0, hi: 3 }, V: { mode: 'fixed', lo: 0, hi: 16 }, P: { mode: 'fixed', lo: 0, hi: 45 } };
}
