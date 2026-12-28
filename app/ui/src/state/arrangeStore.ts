// The layout in use: kept in localStorage ("pa.arrange", the shown bottom tab in "pa.docktab"), so a project file
// carries both like the other view settings. Nothing is written until the user changes something.
import { computed, effect, signal, untracked } from '@preact/signals';
import { dock, dockAsked, type DockTab } from './view';
import { readoutLayout } from './ui';
import * as A from './arrange';
import { arranging, onLayoutReset } from './arranging';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
const read = (k: string) => { if (automated) return null; try { return localStorage.getItem(k); } catch { return null; } };
const write = (k: string, v: string) => { if (!automated) try { localStorage.setItem(k, v); } catch { /* session only */ } };

export const kept = signal<A.Kept>(A.readKept(read('pa.arrange'), readoutLayout.peek()));
export const arr = computed(() => kept.value.arr ?? A.defaultArr(readoutLayout.value));
/** The tab wanted in each bottom panel. */
const tab0 = A.readActive(read('pa.docktab'));
export const wanted = signal<string[]>(tab0.length ? tab0 : [dock.peek()]);
export const shown = computed(() => A.activeOf(arr.value, wanted.value));
export { arranging };

let first = kept.peek();
effect(() => { const k = kept.value; if (k !== first) write('pa.arrange', JSON.stringify(k)); first = undefined as never; });
let firstAct = wanted.peek();
effect(() => { const w = wanted.value; if (w !== firstAct) write('pa.docktab', JSON.stringify(w)); firstAct = undefined as never; });

const isPanel = (t: string): t is DockTab => !A.secOf(t);
if (wanted.peek()[0] && isPanel(wanted.peek()[0])) dock.value = wanted.peek()[0] as DockTab;

export const setArr = (a: A.Arr) => { if (a !== arr.peek()) kept.value = { ...kept.peek(), arr: a }; };
/** Show a tab of panel `g`. */
export function pickTab(g: number, t: string) {
  const w = [...shown.peek()]; w[g] = t; wanted.value = w;
  if (isPanel(t)) dock.value = t;
}
/** A command or a fault opens its tab, hidden or not. */
export function reveal(t: DockTab) {
  let a = arr.peek();
  if (A.groupOf(a, t) < 0) { a = A.move(a, t, 'g0', null); setArr(a); }
  const g = A.groupOf(a, t);
  if (shown.peek()[g] !== t) { const w = [...shown.peek()]; w[g] = t; wanted.value = w; }
}
dockAsked.push(reveal);
// dock.value set by itself opens the tab too; a tab hidden or moved away hands dock.value to one in sight.
effect(() => { const t = dock.value; untracked(() => { if (!shown.peek().includes(t)) reveal(t); }); });
effect(() => {
  const s = shown.value;
  untracked(() => {
    if (s.includes('Checks')) { if (dock.peek() !== 'Checks') dock.value = 'Checks'; return; }
    if (!s.includes(dock.peek())) { const t = s.find(isPanel); if (t) dock.value = t as DockTab; }
  });
});

/** View > Reset layout: the app's own layout again. Own layouts stay. */
function resetArrange() {
  kept.value = { ...kept.peek(), arr: null, name: '', mine: null };
  wanted.value = ['Logic']; dock.value = 'Logic';
}
onLayoutReset.push(resetArrange);
/** The settings of a project that was opened. */
export function applyArrange(s: Record<string, string>) {
  if (s['pa.arrange']) kept.value = A.mergeKept(kept.peek(), A.readKept(s['pa.arrange'], readoutLayout.peek()));
  const w = A.readActive(s['pa.docktab']);
  if (w.length) { wanted.value = w; if (isPanel(w[0])) dock.value = w[0] as DockTab; }
}
