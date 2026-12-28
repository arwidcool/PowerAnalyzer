// Feeds history.ts from the app's own signals, so code that opens or closes a recording, saves, renames or deletes a
// selection or moves a reference needs no call: each change lands in the undo stack with a plain label.
// Undo and redo set the signals back to the saved lists; `isReplaying` keeps those writes out of the stack.
import { effect } from '@preact/signals';
import { tabs, activeTab, type Tab } from './capture';
import { sels, activeSel, tabName, type Sel } from './sel';
import { refs, type Ref } from './refs';
import { push, undo, undoLabel, done, entries, hooks, isReplaying, amendTop, limits, type Entry, type Held } from './history';
import { showToast } from './ui';

let pending: string | null = null;
/** The label for the next recording that appears (Crop, Downsample, Open project): used once. */
export function labelNext(l: string) { pending = l; }

hooks.onError = (e, what) => showToast(`Undo failed: ${what}. ${e.message}`, 5000, { kind: 'error' });

/** The newest save of a selection: a rename within 10 s folds into it ("Save selection \"Boot\""). */
let lastSave: { id: number; ent: Entry; at: number } | null = null;
let prevTabs: Tab[] = tabs.peek(), prevSels: Sel[] = sels.peek(), prevRefs: Ref[] = refs.peek();

/** A recording an entry keeps: its rows and levels, plus its raw bytes when they are not a file on disk. */
const held = (t: Tab): Held => ({
  key: t.cap,
  bytes: () => { const m = t.cap.memory(), s = t.cap.source ?? t.cap.rowFile; return m.rows + m.pyramid + (s && !(typeof File !== 'undefined' && s instanceof File) ? s.size : 0); },
  open: () => tabs.peek().some(x => x.cap === t.cap),
});

/** Undo can bring all open recordings back once they are closed. */
export const canReopen = () => { const t = tabs.peek().map(held); return t.reduce((n, h) => n + h.bytes(), 0) <= limits.held; };

effect(() => {
  const now = tabs.value;
  if (isReplaying()) { prevTabs = now; return; }
  const before = prevTabs; prevTabs = now;
  const add = now.filter(t => !before.some(b => b.id === t.id)), gone = before.filter(b => !now.some(t => t.id === b.id));
  if (add.length) {
    const label = pending ?? (add.length === 1 ? `Open ${add[0].cap.name}` : `Open ${add.length} recordings`); pending = null;
    const was = activeTab.peek();
    push({
      label, holds: add.map(held),
      undo: () => { tabs.value = tabs.peek().filter(t => !add.some(a => a.id === t.id)); activeTab.value = tabs.peek().some(t => t.id === was) || was === 0 ? was : 0; },
      redo: () => { tabs.value = [...tabs.peek(), ...add.filter(a => !tabs.peek().some(t => t.id === a.id))]; activeTab.value = add[add.length - 1].id; },
    });
  } else if (gone.length) {
    const idx = gone.map(g => before.indexOf(g)), was = activeTab.peek();
    const label = gone.length === 1 ? `Close ${gone[0].cap.name}` : `Close ${gone.length} recordings`;
    push({
      label, holds: gone.map(held),
      undo: () => { const l = tabs.peek().slice(); gone.forEach((g, i) => l.splice(Math.min(idx[i], l.length), 0, g)); tabs.value = l; activeTab.value = was; },
      redo: () => { tabs.value = tabs.peek().filter(t => !gone.some(g => g.id === t.id)); if (!tabs.peek().some(t => t.id === activeTab.peek())) activeTab.value = tabs.peek().length ? tabs.peek()[tabs.peek().length - 1].id : 0; },
    });
  }
});

effect(() => {
  const now = sels.value;
  if (isReplaying()) { prevSels = now; return; }
  const before = prevSels; prevSels = now;
  if (now === before) return;
  const nm = (s: Sel) => `"${s.name}"`;
  const added = now.filter(s => !before.some(b => b.id === s.id)), gone = before.filter(b => !now.some(s => s.id === b.id));
  const kept = now.filter(s => before.some(b => b.id === s.id));
  const changed = kept.filter(s => { const b = before.find(x => x.id === s.id)!; return b.name !== s.name || b.t0 !== s.t0 || b.t1 !== s.t1 || b.color !== s.color; });
  let label: string, merge: string | undefined;
  if (added.length === 1 && !gone.length && !changed.length) label = `Save selection ${nm(added[0])}`;
  else if (gone.length === 1 && !added.length && !changed.length) label = `Delete selection ${nm(gone[0])}`;
  else if (changed.length === 1 && !added.length && !gone.length) {
    const b = before.find(x => x.id === changed[0].id)!;
    if (b.name !== changed[0].name) label = `Rename ${nm(b)}`; else { label = `Move selection ${nm(changed[0])}`; merge = 'selmove' + b.id; }
  } else label = gone.length && !added.length && !changed.length ? 'Delete all selections' : 'Change selections';
  if (label.startsWith('Rename') && lastSave && changed.length === 1 && lastSave.id === changed[0].id && Date.now() - lastSave.at < 10000
    && amendTop(lastSave.ent, `Save selection ${nm(changed[0])}`, () => { sels.value = now; })) return;
  const ent = push({
    label, merge,
    undo: () => { sels.value = before; if (typeof activeSel.peek() === 'number' && !before.some(s => s.id === activeSel.peek())) activeSel.value = null; },
    redo: () => { sels.value = now; if (typeof activeSel.peek() === 'number' && !now.some(s => s.id === activeSel.peek())) activeSel.value = null; },
  });
  lastSave = label.startsWith('Save selection') && added.length === 1 ? { id: added[0].id, ent, at: Date.now() } : null;
  if (gone.length === 1 && label.startsWith('Delete')) {
    showToast(`Selection ${nm(gone[0])} deleted.`, 6000, { action: { label: 'Undo', run: () => { if (entries.peek()[done.peek() - 1] === ent) undo(); } } });
  }
});

effect(() => {
  const now = refs.value;
  if (isReplaying()) { prevRefs = now; return; }
  const before = prevRefs; prevRefs = now;
  const add = now.filter(r => !before.some(b => b.tab === r.tab)), gone = before.filter(b => !now.some(r => r.tab === b.tab));
  const moved = now.filter(r => before.some(b => b.tab === r.tab && b.off !== r.off));
  if (!add.length && !gone.length && !moved.length) return;   // shown or hidden: a view setting
  push({
    label: add.length ? `Add reference ${tabName(add[0].tab)}` : gone.length ? (gone.length === 1 ? 'Remove reference' : 'Remove references') : moved.length === 1 ? 'Move reference' : 'Align references',
    merge: !add.length && !gone.length && moved.length === 1 ? 'refmove' + moved[0].tab : undefined,
    undo: () => { refs.value = before; }, redo: () => { refs.value = now; },
  });
});

export { undoLabel };
