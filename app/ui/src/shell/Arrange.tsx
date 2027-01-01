// Arrange mode: the drag of sections and tabs, the menus on their handles, the columns of the side panes, the hidden
// tray, and the layout picker with Undo, Reset and Done. The data is state/arrange.ts.
import { signal } from '@preact/signals';
import { Fragment, type ComponentChildren } from 'preact';
import { createPortal } from 'preact/compat';
import { useState } from 'preact/hooks';
import { openMenu, readoutLayout, dialog, libMini } from '@/state/ui';
import { dock, logI, win, tracks, setTrack, settingsPage, type DockTab, type TrackId } from '@/state/view';
import { rangeOn } from '@/state/trackh';
import { outs, openPart, closePart } from '@/state/popout';
import { layout, fly, paneSize, setPaneSize, place, resetLayout } from './Dock';
import { setFold } from './Fold';
import { pickSec, pickSide } from './SideTabs';
import { SIDE_TABS, type SideTab } from '@/state/sidetabs';
import * as A from '@/state/arrange';
import { arr, arranging, kept, setArr, shown, wanted } from '@/state/arrangeStore';

/* ---------- where things sit, for the panes and rails ---------- */
export const inColumn = (id: A.SecId, col: 'left' | 'right') => arr.value[col].includes(id);
/** The sections of a side pane that exist in this readouts layout. */
export const columnIds = (col: 'left' | 'right') => arr.value[col].filter(id => A.available(id, readoutLayout.value));
export const columnNames = (col: 'left' | 'right') => columnIds(col).map(id => A.SECTION_NAME[id]);
/** The rail names of the right pane while a recording is open. */
export function reviewNames() {
  const here = columnIds('right'), foreign = here.filter(id => A.homeOf(id, readoutLayout.value) === 'left' || id === 'instrument');
  return [...(here.includes('selections') ? ['Selections'] : []), 'Cursors', 'Record', ...(here.includes('battlife') ? ['Battery life'] : []),
    ...foreign.filter(id => id !== 'prot').map(id => A.SECTION_NAME[id]), ...(here.includes('prot') ? ['Protection'] : [])];
}
/** A rail name picked: its tab comes to the front, a folded section opens. */
export function openSec(name: string) {
  if ((SIDE_TABS as readonly string[]).includes(name)) { pickSide(name as SideTab); return; }
  const id = A.SECTION_IDS.find(s => A.SECTION_NAME[s] === name);
  if (id === 'device' || id === 'relays' || id === 'range' || id === 'port') setFold(id, true);
}

/** A command needs a section: show it where it is, a hidden one comes home. */
export function bring(id: A.SecId) {
  let col = A.columnOf(arr.peek(), id);
  if (col === 'off') { col = A.homeOf(id, readoutLayout.peek()); setArr(A.move(arr.peek(), id, col, null)); }
  if (col === 'bottom') {
    const tab = `sec:${id}`, w = [...shown.peek()];
    w[A.groupOf(arr.peek(), tab)] = tab; wanted.value = w;
    if (outs.peek().dock) openPart('dock'); else if (layout.peek().dock.p === 'rail') place('dock', 'dock');
    return;
  }
  pickSec(id);
  const k = col === 'left' ? 'lib' : 'side';
  if (outs.peek()[k]) openPart(k); else if (layout.peek()[k].p === 'rail') place(k, 'dock');
  if (k === 'lib') libMini.value = false;
}

/* ---------- moves, with Undo ---------- */
type Panes = A.Snapshot['panes'];
interface Step { arr: A.Arr | null; act: string[]; panes: Panes; mini: boolean }
const past: Step[] = [];
export const undoCount = signal(0);
const panesNow = (): Panes => ({ lib: layout.peek().lib.p, side: layout.peek().side.p, dock: layout.peek().dock.p });
function setPanes(p: Panes) { for (const k of ['lib', 'side', 'dock'] as const) if (layout.peek()[k].p !== p[k]) place(k, p[k]); fly.value = null; }
function remember() {
  past.push({ arr: kept.peek().arr, act: wanted.peek(), panes: panesNow(), mini: libMini.peek() });
  if (past.length > 50) past.shift();
  undoCount.value = past.length;
}
export function change(next: A.Arr) { if (next === arr.peek()) return; remember(); setArr(next); }
export function moveItem(id: string, zone: A.Zone, before: string | null) {
  const next = A.move(arr.peek(), id, zone, before);
  if (next === arr.peek()) return;
  change(next);
  const sec = A.secOf(id), tab = sec ? `sec:${sec}` : id, g = A.groupOf(next, tab);
  if (g >= 0) { const w = [...shown.peek()]; w[g] = tab; wanted.value = w; if (!sec) dock.value = tab as DockTab; }
}
export const hideItem = (id: string) => moveItem(id, 'off', null);
export function undo() {
  const s = past.pop(); if (!s) return;
  undoCount.value = past.length;
  kept.value = { ...kept.peek(), arr: s.arr }; wanted.value = s.act; setPanes(s.panes); libMini.value = s.mini;
}

/* ---------- named layouts ---------- */
function snapshot(): A.Snapshot {
  const t = tracks.peek();
  return { arr: arr.peek(), act: shown.peek(), panes: panesNow(), mini: libMini.peek(), dockH: paneSize.peek().dock, tracks: [t.I, t.V, t.P], logI: logI.peek(), win: win.peek(), range: rangeOn.peek() };
}
function show(s: A.Snapshot, name: string, mine: A.Snapshot | null) {
  settingsPage.value = null;
  kept.value = { ...kept.peek(), arr: s.arr, name, mine };
  wanted.value = s.act;
  if (s.act[0] && !A.secOf(s.act[0])) dock.value = s.act[0] as DockTab;
  setPanes(s.panes); libMini.value = s.mini; setPaneSize('dock', s.dockH);
  (['I', 'V', 'P'] as TrackId[]).forEach((k, i) => { if (s.tracks[i]) setTrack(k, true); });
  (['I', 'V', 'P'] as TrackId[]).forEach((k, i) => { if (!s.tracks[i]) setTrack(k, false); });
  logI.value = s.logI; win.value = s.win; rangeOn.value = s.range;
}
export const layoutLabel = () => kept.value.name || 'Default';
export const layoutNames = () => [...Object.keys(A.BUILTIN), ...Object.keys(kept.value.saved)];
export function pickLayout(name: string) {
  const k = kept.peek(), s = name ? k.saved[name] ?? A.BUILTIN[name] : k.mine;
  if (!s) { if (!name) kept.value = { ...k, name: '' }; return; }
  if (name === k.name && !name) return;
  // The user's own layout is put by while a named one is shown.
  const mine = !k.name ? snapshot() : k.mine;
  show(s, name, name ? mine : null);
}
export function saveAs(raw: string) {
  const n = A.cleanName(raw); if (!n) return false;
  const k = kept.peek();
  kept.value = { ...k, saved: { ...k.saved, [n]: snapshot() }, name: n, mine: !k.name ? snapshot() : k.mine };
  return true;
}
/** Deletes the named layout that is shown. The user's own comes back. */
export function dropLayout(name: string) { pickLayout(''); kept.value = A.remove(kept.peek(), name); }
/** Back to the layout as named; Default goes back to the app's own. */
export function reset() {
  remember();
  const k = kept.peek(), s = k.saved[k.name] ?? A.BUILTIN[k.name];
  if (s) { show(s, k.name, k.mine); return; }
  resetLayout(); libMini.value = false;
}

/* ---------- arrange mode ---------- */
let back: ('lib' | 'side' | 'dock')[] = [];
function escDone(e: KeyboardEvent) {
  if (e.key !== 'Escape' || openMenu.value || dialog.value || settingsPage.value || dnd.value || (e.target as HTMLElement).closest?.('input')) return;
  e.preventDefault(); endArrange();
}
export function startArrange() {
  past.length = 0; undoCount.value = 0; fly.value = null;
  // A pane in its own window cannot take a drag from this one: it comes home while arranging.
  back = (['lib', 'side', 'dock'] as const).filter(k => !!outs.peek()[k]);
  back.forEach(closePart);
  arranging.value = true;
  addEventListener('keydown', escDone);
}
export function endArrange() {
  arranging.value = false; openMenu.value = null;
  removeEventListener('keydown', escDone);
  back.forEach(k => openPart(k)); back = [];
}

/* ---------- drag ---------- */
interface Drag { id: string; doc: Document; x: number; y: number; zone: A.Zone | null; before: string | null; line: DOMRect | null; lane: DOMRect | null }
export const dnd = signal<Drag | null>(null);

/** Where a drop at this point would go: the zone under it, the item it goes before, the insert line. */
function target(doc: Document, id: string, x: number, y: number): Pick<Drag, 'zone' | 'before' | 'line' | 'lane'> {
  const none = { zone: null, before: null, line: null, lane: null };
  const z = (doc.elementFromPoint(x, y) as HTMLElement | null)?.closest<HTMLElement>('[data-zone]');
  if (!z) return none;
  const zone = z.dataset.zone as A.Zone, sec = A.secOf(id), tabs = zone === 'g0' || zone === 'g1';
  if (!sec && !tabs) return none;
  const zr = z.getBoundingClientRect(), a = arr.peek();
  // One panel: its right half makes the second one.
  if (tabs && a.groups.length < 2 && z.parentElement?.childElementCount === 1 && zr.width >= 700 && x > zr.left + zr.width / 2
    && y > zr.top + 40 && a.groups[0].some(t => t !== id)) {
    return { zone: 'split', before: null, line: null, lane: new DOMRect(zr.left + zr.width / 2, zr.top, zr.width / 2, zr.height) };
  }
  const scope = tabs ? z.querySelector<HTMLElement>('.dstrip') ?? z : z;
  const items = [...scope.querySelectorAll<HTMLElement>('[data-item]')].filter(i => A.secOf(i.dataset.item!) !== sec || (!sec && i.dataset.item !== id));
  const at = items.find(i => { const r = i.getBoundingClientRect(); return tabs ? x < r.left + r.width / 2 : y < r.top + r.height / 2; });
  const r = (at ?? items[items.length - 1])?.getBoundingClientRect();
  const line = !r ? null : tabs ? new DOMRect(at ? r.left - 5 : r.right + 4, r.top + 6, 2, r.height - 10) : new DOMRect(r.left, at ? r.top - 1 : r.bottom - 1, r.width, 2);
  return { zone, before: at?.dataset.item ?? null, line, lane: zr };
}

/** Press and move 5 px to drag; less is a click. Esc or a lost pointer cancels. */
export function startDrag(e: PointerEvent, id: string, onClick?: (el: HTMLElement) => void) {
  const el = e.currentTarget as HTMLElement;
  if (e.button !== 0 || (e.target as HTMLElement).closest('.xb')) return;
  e.preventDefault();
  const doc = el.ownerDocument, w = doc.defaultView!, x0 = e.clientX, y0 = e.clientY;
  let live = false;
  const stop = () => { w.removeEventListener('pointermove', mv); w.removeEventListener('pointerup', up); w.removeEventListener('pointercancel', stop); w.removeEventListener('keydown', key, true); dnd.value = null; doc.body.classList.remove('dragging'); };
  const mv = (m: PointerEvent) => {
    if (!live && Math.abs(m.clientX - x0) + Math.abs(m.clientY - y0) < 5) return;
    live = true; doc.body.classList.add('dragging');
    dnd.value = { id, doc, x: m.clientX, y: m.clientY, ...target(doc, id, m.clientX, m.clientY) };
  };
  const up = () => { const d = dnd.value; stop(); if (!live) onClick?.(el); else if (d?.zone) moveItem(id, d.zone, d.before); };
  const key = (k: KeyboardEvent) => { if (k.key === 'Escape') { k.preventDefault(); k.stopPropagation(); stop(); } };
  w.addEventListener('pointermove', mv); w.addEventListener('pointerup', up); w.addEventListener('pointercancel', stop); w.addEventListener('keydown', key, true);
}

/* ---------- the menu on a handle or a tab ---------- */
export interface Item { label: string; off?: boolean; run: () => void }
const menu = signal<{ doc: Document; x: number; y: number; items: Item[]; from: string } | null>(null);
/** `from`: a selector that finds the opener again, so the keyboard stays on what was moved. */
export function openItems(el: HTMLElement, items: Item[], from: string, at?: { x: number; y: number }) {
  const r = el.getBoundingClientRect();
  menu.value = { doc: el.ownerDocument, x: at?.x ?? r.left, y: at?.y ?? r.bottom + 2, items, from };
  openMenu.value = '__arr';
}
function closeItems() {
  const m = menu.peek(); menu.value = null; openMenu.value = null;
  if (m) setTimeout(() => m.doc.querySelector<HTMLElement>(m.from)?.focus(), 0);
}
function ItemMenu() {
  const m = menu.value;
  if (!m || openMenu.value !== '__arr') return null;
  const key = (e: KeyboardEvent) => {
    const all = [...(e.currentTarget as HTMLElement).querySelectorAll<HTMLButtonElement>('button:not(:disabled)')], i = all.indexOf(e.target as HTMLButtonElement);
    if (e.key === 'Escape' || e.key === 'Tab') { e.preventDefault(); e.stopPropagation(); closeItems(); return; }
    if (e.key !== 'ArrowDown' && e.key !== 'ArrowUp') return;
    e.preventDefault(); e.stopPropagation();
    all[(i + (e.key === 'ArrowDown' ? 1 : all.length - 1)) % all.length]?.focus();
  };
  return createPortal(
    <div class="drop ctxmenu dmenu" role="menu" onKeyDown={key as never} ref={el => {
      if (!el) return;
      const w = el.ownerDocument.defaultView!;
      el.style.left = `${Math.max(4, Math.min(m.x, w.innerWidth - el.offsetWidth - 8))}px`;
      el.style.top = `${Math.max(4, m.y + el.offsetHeight > w.innerHeight - 4 ? m.y - el.offsetHeight - 30 : m.y)}px`;
      if (!el.contains(el.ownerDocument.activeElement)) el.querySelector<HTMLButtonElement>('button:not(:disabled)')?.focus();
    }}>
      {m.items.map(i => <button key={i.label} role="menuitem" class={`it ${i.off ? 'dis' : ''}`} disabled={i.off} onClick={() => { closeItems(); i.run(); }}><span class="ck" /><span>{i.label}</span><span /></button>)}
    </div>, m.doc.body);
}

export function sectionItems(id: A.SecId): Item[] {
  const a = arr.peek(), col = A.columnOf(a, id), avail = (s: A.SecId) => A.available(s, readoutLayout.peek());
  return [
    { label: 'Move up', off: A.step(a, id, -1, avail) === a, run: () => change(A.step(arr.peek(), id, -1, avail)) },
    { label: 'Move down', off: A.step(a, id, 1, avail) === a, run: () => change(A.step(arr.peek(), id, 1, avail)) },
    { label: 'To left', off: col === 'left', run: () => moveItem(id, 'left', null) },
    { label: 'To right', off: col === 'right', run: () => moveItem(id, 'right', null) },
    { label: 'To bottom', off: col === 'bottom', run: () => moveItem(id, 'g0', null) },
    { label: 'Hide', off: col === 'off', run: () => hideItem(id) },
  ];
}

export function DragLayer() {
  const d = dnd.value;
  const box = (r: DOMRect) => `left:${r.x}px;top:${r.y}px;width:${r.width}px;height:${r.height}px`;
  return (
    <>
      <ItemMenu />
      {d && createPortal(<>
        {d.lane && <div class="arr-lane" style={box(d.lane)}></div>}
        {d.line && <div class="arr-line" style={box(d.line)}></div>}
        <div class="arr-ghost" style={`left:${d.x + 12}px;top:${d.y + 10}px`}><i class="grip"></i>{A.tabName(d.id)}</div>
      </>, d.doc.body)}
    </>
  );
}

/* ---------- the side panes ---------- */
/** A section while arranging: a head to drag by, its menu, and hide. */
function SecHead({ id }: { id: A.SecId }) {
  const name = A.SECTION_NAME[id];
  return (
    <div class={`lsec arr ${dnd.value?.id === id ? 'moving' : ''}`} data-item={id}>
      <div class="ahead">
        <button class="ahandle" data-handle={id} aria-haspopup="menu" aria-label={`Move ${name}`}
          onPointerDown={e => startDrag(e as unknown as PointerEvent, id, el => openItems(el, sectionItems(id), `[data-handle="${id}"]`))}
          onKeyDown={e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); openItems(e.currentTarget as HTMLElement, sectionItems(id), `[data-handle="${id}"]`); } }}>
          <i class="grip"></i><b>{name}</b></button>
        <button class="xb" title="Hide" aria-label={`Hide ${name}`} onClick={() => hideItem(id)}>×</button>
      </div>
    </div>
  );
}
/** One side pane's sections. A section at home is drawn bare, as it always was. */
export function Column({ col, part }: { col: 'left' | 'right'; part: (id: A.SecId) => ComponentChildren }) {
  const r = readoutLayout.value;
  return <>{columnIds(col).map(id => arranging.value ? <SecHead key={id} id={id} />
    : A.homeOf(id, r) === col ? <Fragment key={id}>{part(id)}</Fragment> : <div key={id} class="lsec">{part(id)}</div>)}</>;
}

/** Hidden sections, above the plot while arranging. */
export function HiddenTray() {
  if (!arranging.value) return null;
  const off = arr.value.off.filter(id => A.available(id, readoutLayout.value));
  return (
    <div class="arr-tray" data-zone="off">
      <span class="lab">Hidden</span>
      {off.length === 0 && <span class="mut">Drop a section here</span>}
      {off.map(id => {
        const items = () => sectionItems(id).filter(i => i.label.startsWith('To '));
        return <button key={id} class="hchip" data-item={id} data-handle={id} aria-haspopup="menu"
          onPointerDown={e => startDrag(e as unknown as PointerEvent, id, el => openItems(el, items(), `[data-handle="${id}"]`))}
          onKeyDown={e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); openItems(e.currentTarget as HTMLElement, items(), `[data-handle="${id}"]`); } }}>
          <i class="grip"></i>{A.SECTION_NAME[id]}</button>;
      })}
    </div>
  );
}

/* ---------- picker and edit buttons ---------- */
function LayoutPick() {
  const open = openMenu.value === '__layout';
  const [ask, setAsk] = useState<{ mode: 'save' | 'rename' | 'delete'; text: string } | null>(null);
  const close = () => { openMenu.value = null; setAsk(null); };
  const own = kept.value.name && kept.value.saved[kept.value.name] ? kept.value.name : '';
  const done = () => {
    if (!ask) return;
    if (ask.mode === 'save' && !saveAs(ask.text)) return;
    if (ask.mode === 'rename') { const next = A.rename(kept.peek(), own, ask.text); if (next === kept.peek()) return; kept.value = next; }
    if (ask.mode === 'delete') dropLayout(own);
    close();
  };
  const row = (label: string, ck: boolean, run: () => void, off = false) => (
    <button key={label} role="menuitem" class={`it ${off ? 'dis' : ''}`} disabled={off} onClick={run}><span class="ck">{ck ? '✓' : ''}</span><span>{label}</span><span /></button>);
  return (
    <div class="mwrap laypick">
      <button class={'mbtn' + (open ? ' open' : '')} aria-haspopup="menu" aria-expanded={open} title="Layouts"
        onMouseDown={e => { e.preventDefault(); setAsk(null); openMenu.value = open ? null : '__layout'; }}
        onClick={e => { if (e.detail === 0) { setAsk(null); openMenu.value = open ? null : '__layout'; } }}><span>{layoutLabel()}</span><i class="dn">▾</i></button>
      {open && (
        <div class="drop" role="menu" aria-label="Layouts" onKeyDown={e => { if (e.key === 'Escape') { e.stopPropagation(); close(); } }}>
          {row('Default', !kept.value.name, () => { pickLayout(''); close(); })}
          {layoutNames().map(n => row(n, n === kept.value.name, () => { pickLayout(n); close(); }))}
          <hr />
          {ask === null ? <>
            {row('Save as...', false, () => setAsk({ mode: 'save', text: own }))}
            {row('Rename...', false, () => setAsk({ mode: 'rename', text: own }), !own)}
            {row('Delete', false, () => setAsk({ mode: 'delete', text: own }), !own)}
          </> : ask.mode === 'delete'
            ? <div class="savebox"><span>Delete {own}?</span><button class="btn2 sm" ref={el => el?.focus()} onClick={done}>Delete</button></div>
            : <div class="savebox"><input placeholder="Name" aria-label="Layout name" value={ask.text} maxLength={A.NAME_MAX} ref={el => { if (el && el.ownerDocument.activeElement !== el) el.focus(); }}
              onInput={e => setAsk({ ...ask, text: (e.target as HTMLInputElement).value })} onKeyDown={e => { e.stopPropagation(); if (e.key === 'Enter') done(); if (e.key === 'Escape') close(); }} />
              <button class="btn2 sm" disabled={!A.cleanName(ask.text)} title={ask.text.trim() && !A.cleanName(ask.text) ? 'Name taken.' : undefined} onClick={done}>{ask.mode === 'save' ? 'Save' : 'Rename'}</button></div>}
        </div>
      )}
    </div>
  );
}
/** At the right end of the menu bar. */
export function LayoutControls() {
  const on = arranging.value;
  return (
    <div class="laybar">
      {on && <span class="hint">Drag sections and tabs</span>}
      <LayoutPick />
      {on ? <>
        <button class="btn2 xs" disabled={!undoCount.value} onClick={undo}>Undo</button>
        <button class="btn2 xs" title={kept.value.name ? 'Back to this layout as saved' : 'Back to the default layout'} onClick={reset}>Reset</button>
        <button class="btn2 xs done" title="Done (Esc)" onClick={endArrange}>Done</button>
      </> : <button class="btn2 xs" title="Arrange sections and tabs" onClick={startArrange}>Layout</button>}
    </div>
  );
}
