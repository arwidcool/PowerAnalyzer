// Marks on the plot. Live marks last as long as the unit: the time starts again with another one. Those of a recording
// are kept on this PC at once and go into its .pacap file when that is written.
import { effect, signal } from '@preact/signals';
import { link } from './stream';
import { tabs, type Capture, type CapHeader } from './capture';
import { push } from './history';
import { recKey } from './reckey';
import { showToast } from './ui';
import { cleanText, inOrder, keep, MAX_MARKS, nextName, readKept, type KeptMark, type Mark } from './markmath';

export type { Mark };
export const marks = signal<Mark[]>([]);
/** The mark whose text is being typed. */
export const markEdit = signal<{ id: number; at: 'plot' | 'list' } | null>(null);
let nextId = 1;

const without = (id: number) => { marks.value = marks.peek().filter(m => m.id !== id); };
const put = (m: Mark) => { marks.value = [...marks.peek().filter(x => x.id !== m.id), m]; };
export const marksOf = (tab: number) => inOrder(marks.value.filter(m => m.tab === tab));
export const relMarks = (tab: number, t0: number, t1?: number) => keep(marks.peek(), tab, t0, t1);

export function addMark(tab: number, t: number): number | null {
  if (marks.peek().filter(m => m.tab === tab).length >= MAX_MARKS) { showToast(`${MAX_MARKS} marks at most.`, 3500); return null; }
  const m: Mark = { id: nextId++, tab, t, text: nextName(marks.peek(), tab) };
  put(m);
  push({ label: `Add mark "${m.text}"`, undo: () => without(m.id), redo: () => put(m) });
  markEdit.value = { id: m.id, at: 'plot' };
  return m.id;
}
/** A mark the app sets by itself: no text to type, not in the undo list. */
export function autoMark(tab: number, t: number, text: string) {
  if (marks.peek().filter(m => m.tab === tab).length < MAX_MARKS) put({ id: nextId++, tab, t, text });
}
export function renameMark(id: number, text: string) {
  const old = marks.peek().find(m => m.id === id), s = cleanText(text);
  if (!old || !s || s === old.text) return;
  const now = { ...old, text: s };
  put(now);
  push({ label: `Rename mark "${old.text}"`, undo: () => put(old), redo: () => put(now) });
}
export function removeMark(id: number) {
  const m = marks.peek().find(x => x.id === id); if (!m) return;
  without(id);
  push({ label: `Delete mark "${m.text}"`, undo: () => put(m), redo: () => without(id) });
}

/* ---------- files ---------- */
/** Tabs whose marks are here already. */
const seen = new Set<number>();
/** Marks of a tab as a project or a file holds them. */
export function setTabMarks(tab: number, list: unknown) {
  const cap = tabs.peek().find(t => t.id === tab)?.cap; if (!cap) return;
  seen.add(tab);
  marks.value = [...marks.peek().filter(m => m.tab !== tab), ...readKept(list).map(m => ({ id: nextId++, tab, t: cap.t0 + m.t, text: m.text }))];
}
/** The header with the note and the marks as they are now. */
export function headerNow(tab: number, cap: Capture): CapHeader {
  const m = relMarks(tab, cap.t0);
  return { ...cap.header!, note: cap.note || undefined, marks: m.length ? m : undefined };
}

const KEY = 'pa.marks', automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
/** `of`: the marks of the file these were made on. A file with others was written later or elsewhere: it wins. */
type Store = Record<string, { of: string; m: KeptMark[] }>;
const read = (): Store => { try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; } };
const inFile = (h: CapHeader | null) => JSON.stringify(readKept(h?.marks));
let failed = false;
function store(list: [CapHeader | null, KeptMark[]][]) {
  if (automated || !list.length) return;
  const all = read(), was = JSON.stringify(all);
  for (const [h, m] of list) {
    const k = recKey(h), of = inFile(h);
    delete all[k];
    if (JSON.stringify(m) !== of) all[k] = { of, m };
  }
  const keys = Object.keys(all);
  for (const k of keys.slice(0, Math.max(0, keys.length - 100))) delete all[k];
  const now = JSON.stringify(all);
  if (now === was) return;
  try { localStorage.setItem(KEY, now); failed = false; }
  catch (e) { if (!failed) showToast(`Marks not kept: ${(e as Error).message}`, 5000, { kind: 'error' }); failed = true; }
}
/** Marks made on a recording that still runs, kept in case it never stops cleanly. */
export const storeRunning = (cap: Capture, offset: number) => store([[cap.header, relMarks(0, cap.t0 + offset)]]);

/** Called once by the app. Not at load: stream.ts loads this file before its own signals exist. */
export function startMarks() {
  effect(() => { marks.value; store(tabs.peek().filter(t => seen.has(t.id)).map(t => [t.cap.header, relMarks(t.id, t.cap.t0)])); });
  effect(() => {
    for (const t of tabs.value) {
      if (seen.has(t.id)) continue;
      // after the change that opened it: a project puts its own marks in first
      queueMicrotask(() => {
        if (seen.has(t.id)) return;
        const k = automated ? undefined : read()[recKey(t.cap.header)];
        setTabMarks(t.id, k && k.of === inFile(t.cap.header) ? k.m : t.cap.header?.marks);
      });
    }
  });
  let linkWas = -1;
  effect(() => { const l = link.value, id = l?.id; if (id === undefined || id === linkWas) return; linkWas = id; if (!l!.kept && marks.peek().some(m => m.tab === 0)) marks.value = marks.peek().filter(m => m.tab !== 0); });
}
