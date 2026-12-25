// Undo, redo and history (mockup screen 49). One stack for recording and selection actions.
//
// API for any action:
//   import { push } from '@/state/history';
//   push({ label: 'Rename "a"', undo: () => ..., redo: () => ... });   // after the change is made
// `undo` puts the state back, `redo` makes the change again; both must be safe to call any number of times in turn.
// Pass `merge: 'key'` to fold a burst of the same action (a drag) into one entry: the first undo is kept, the newest
// redo replaces the old one. `batch(label, fn)` turns every entry pushed inside `fn` into one entry.
// Selections, recordings (open, close) and the overlay are pushed by `historyWatch.ts` from their signals, so code
// that changes them needs no call. No import of the app's other state: this file runs in the node tests.
import { signal, computed } from '@preact/signals';

/** Something heavy an entry keeps alive (a closed recording): its size now, and whether it is still open elsewhere. */
export interface Held { key: unknown; bytes(): number; open(): boolean }
export interface Entry { label: string; undo(): void; redo(): void; at: number; merge?: string; holds?: Held[] }

const MAX = 60;
/** Most bytes of closed recordings the list may keep. */
export const MAX_HELD = 512e6;
export const limits = { held: MAX_HELD };

/** Bytes of what these entries keep alive that is not open any more, each thing once. */
export function heldBytes(list: Entry[] = entries.peek()): number {
  const seen = new Set<unknown>();
  let n = 0;
  for (const e of list) for (const h of e.holds ?? []) if (!seen.has(h.key)) { seen.add(h.key); if (!h.open()) n += h.bytes(); }
  return n;
}
/** Oldest entries dropped until the rest fits the count and the bytes. */
function bound(list: Entry[]): Entry[] {
  let cut = list.length > MAX ? list.length - MAX : 0;
  while (cut < list.length && heldBytes(list.slice(cut)) > limits.held) cut++;
  return cut ? list.slice(cut) : list;
}
/** Every entry, oldest first. The first `done` of them are applied, the rest were undone. */
export const entries = signal<Entry[]>([]);
export const done = signal(0);
export const canUndo = computed(() => done.value > 0);
export const canRedo = computed(() => done.value < entries.value.length);
export const undoLabel = computed(() => (done.value > 0 ? entries.value[done.value - 1].label : ''));
export const redoLabel = computed(() => (done.value < entries.value.length ? entries.value[done.value].label : ''));

let replaying = 0;
let collect: Entry[] | null = null;
/** A failure while undoing or redoing: the app sets this to show a toast. */
export const hooks: { onError: (e: Error, what: string) => void } = { onError: () => {} };

/** True while undo or redo runs: watchers must not record the changes it makes. */
export const isReplaying = () => replaying > 0;

export function push(e: { label: string; undo(): void; redo(): void; merge?: string; at?: number; holds?: Held[] }): Entry {
  const ent: Entry = { label: e.label, undo: e.undo, redo: e.redo, at: e.at ?? Date.now(), merge: e.merge, holds: e.holds };
  if (replaying) return ent;
  if (collect) { collect.push(ent); return ent; }
  const list = entries.peek().slice(0, done.peek());
  const last = list[list.length - 1];
  if (ent.merge && last && last.merge === ent.merge && ent.at - last.at < 1500) {
    list[list.length - 1] = { ...last, redo: ent.redo, at: ent.at };
    entries.value = list; done.value = list.length;
    return list[list.length - 1];
  }
  list.push(ent);
  entries.value = bound(list);
  done.value = entries.peek().length;
  return ent;
}

/** Fold a follow-up change into the newest entry (a rename right after a save): keeps its undo, takes the new label and redo. */
export function amendTop(ent: Entry, label: string, redo: () => void): boolean {
  const list = entries.peek(), i = list.indexOf(ent);
  if (i < 0 || i !== done.peek() - 1 || collect) return false;
  const next = list.slice(); next[i] = { ...ent, label, redo, at: ent.at };
  entries.value = next; return true;
}

function run(fn: () => void, what: string): boolean {
  replaying++;
  try { fn(); return true; } catch (e) { hooks.onError(e as Error, what); return false; } finally { replaying--; }
}

export function undo(): boolean {
  const n = done.peek(); if (n <= 0) return false;
  const e = entries.peek()[n - 1];
  if (!run(e.undo, e.label)) return false;
  done.value = n - 1; return true;
}
export function redo(): boolean {
  const n = done.peek(); if (n >= entries.peek().length) return false;
  const e = entries.peek()[n];
  if (!run(e.redo, e.label)) return false;
  done.value = n + 1; return true;
}
/** Go to the state after `n` entries: undo down to it or redo up to it. */
export function goTo(n: number) {
  n = Math.max(0, Math.min(entries.peek().length, n));
  while (done.peek() > n) if (!undo()) return;
  while (done.peek() < n) if (!redo()) return;
}
/** Make a change that must never enter the list (an automatic trigger capture, a restored selection). */
export function quiet<T>(fn: () => T): T {
  replaying++;
  try { return fn(); } finally { replaying--; }
}
export function clearHistory() { entries.value = []; done.value = 0; }

/** Every entry pushed while `fn` runs becomes one entry. */
export function batch<T>(label: string, fn: () => T): T {
  if (collect || replaying) return fn();
  const mine: Entry[] = collect = [];
  let r: T;
  try { r = fn(); } finally { collect = null; }
  return finishBatch(label, mine, r);
}
export async function batchAsync<T>(label: string, fn: () => Promise<T>): Promise<T> {
  if (collect || replaying) return fn();
  const mine: Entry[] = collect = [];
  let r: T;
  try { r = await fn(); } finally { collect = null; }
  return finishBatch(label, mine, r);
}
function finishBatch<T>(label: string, mine: Entry[], r: T): T {
  if (mine.length === 1) push({ ...mine[0], label: mine[0].label });
  else if (mine.length > 1) push({ label, holds: mine.flatMap(e => e.holds ?? []), undo: () => { for (let i = mine.length - 1; i >= 0; i--) mine[i].undo(); }, redo: () => { for (const e of mine) e.redo(); } });
  return r;
}
