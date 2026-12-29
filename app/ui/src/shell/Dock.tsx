// Docking, from the approved mockup screens 31-33 (round 7): every panel (left, right, bottom) is docked, sent to
// its edge rail, or in its own window (state/popout.ts). A railed panel slides out over the plot when its name is
// clicked. Closing its window puts a panel back where it was. The layout is kept.
import { outs, barHeight, openPart, closePart } from '@/state/popout';
import { readoutLayout, libMini } from '@/state/ui';
import { smallFirstStart } from '@/state/firstStart';
import { edgesFor, fitPanes, MID_W, PLOT_MIN, PLOT_WANT, RAIL, type Fit } from '@/state/fitpanes';
import { effect, signal } from '@preact/signals';
import type { ComponentChildren } from 'preact';
import { Ico } from './icons';
import { PopBtn } from './popout';
import { arranging, onLayoutReset } from '@/state/arranging';
import { scrollToSec } from './secfind';

export type PanelKey = 'lib' | 'side' | 'dock';
export type Place = 'dock' | 'rail';
type Spot = { p: Place };
type Layout = Record<PanelKey, Spot>;

const KEY = 'pa.layout.v1';
const BOTTOM = 26;                                   // status bar
/** Menu plus the toolbar, or plus the tall instrument bar of readouts C. */
export const toolH = () => (readoutLayout.value === 'C' && !outs.value.bar ? barHeight.value : 50);
const TOP_ = () => 34 + toolH();
/** Default pane sizes. The sizes in use are `paneSize`, set by the resizers and kept. */
export const SIZE = { lib: 300, side: 340, dock: 236, rail: 30 };
const SIZE_KEY = 'pa.panes.size';
function loadSize() {
  try { const s = JSON.parse(localStorage.getItem(SIZE_KEY) || '{}'); return { lib: +s.lib || SIZE.lib, side: +s.side || SIZE.side, dock: +s.dock || SIZE.dock }; }
  catch { return { lib: SIZE.lib, side: SIZE.side, dock: SIZE.dock }; }
}
export const paneSize = signal(loadSize());
/** Pane size clamped to the window: side panes at most 45 % of it, the dock leaves 260 px above it. */
export function clampSize(k: PanelKey, v: number) {
  const W = innerWidth || 1600, H = innerHeight || 900;
  return Math.round(k === 'dock' ? Math.max(90, Math.min(H - 260, v)) : Math.max(200, Math.min(W * 0.45, v)));
}
/** The window, and the height of what stands over the plot (shell/fitHead.ts). */
export const winSize = signal({ w: innerWidth || 1600, h: innerHeight || 900 });
export const headSize = signal({ full: 110, folded: 80, plot: PLOT_MIN });
export function setPaneSize(k: PanelKey, v: number | null) {
  paneSize.value = { ...paneSize.value, [k]: v === null ? SIZE[k] : clampSize(k, v) };
  try { localStorage.setItem(SIZE_KEY, JSON.stringify(paneSize.value)); } catch { /* storage off */ }
}
export function resetPaneSizes() { (['lib', 'side', 'dock'] as PanelKey[]).forEach(k => setPaneSize(k, null)); }
import { dockDefault, flyDefault, isLow } from '@/state/dockheight';
/** A low window: the bottom panel's tabs and buttons share one row, and its default height fits what is in it. */
export const lowWindow = () => isLow(innerHeight || 900);
/** The height of the slid out bottom panel. */
const flyDock = () => (paneSize.value.dock === SIZE.dock ? flyDefault(innerHeight || 900, TOP_(), SIZE.dock, SIZE.rail + BOTTOM) : S().dock);
/** What is shown of the panes here. Nothing of this is kept. */
export function fitted_(): Fit {
  const s = S(), { w, h } = winSize.value, a = arranging.value;
  const at = (k: PanelKey, v: number) => ((a || layout.value[k].p === 'dock') && !outs.value[k] ? v : null);
  const f = fitPanes({ w, h, top: TOP_(), foot: BOTTOM, head: headSize.value.full, folded: headSize.value.folded, plot: headSize.value.plot, lib: at('lib', libMini.value && !a ? 52 : s.lib), side: at('side', s.side), dock: at('dock', s.dock) });
  // Arranging shows every pane: only their sizes give way.
  return a ? { ...f, lib: at('lib', s.lib) ?? RAIL, side: at('side', s.side) ?? RAIL, dock: f.dockRail ? 90 : f.dock, libRail: false, sideRail: false, dockRail: false } : f;
}
/** A docked pane there is no room for: it shows as its rail. */
export const forced = (k: PanelKey) => { const f = fitted_(); return k === 'lib' ? f.libRail : k === 'side' ? f.sideRail : f.dockRail; };
const S = () => { const p = paneSize.value; return { lib: clampSize('lib', p.lib), side: clampSize('side', p.side), dock: clampSize('dock', p.dock === SIZE.dock ? dockDefault(innerHeight || 900, TOP_(), SIZE.dock, BOTTOM) : p.dock), rail: SIZE.rail }; };
const EDGE: Record<PanelKey, 'l' | 'r' | 'b'> = { lib: 'l', side: 'r', dock: 'b' };

function defaults(): Layout {
  return { lib: { p: 'dock' }, side: { p: 'dock' }, dock: { p: 'dock' } };
}
/** The panels as a window of this size starts. */
function fitted(): Layout {
  const d = defaults(), e = edgesFor(innerWidth || 1600, innerHeight || 900, libMini.peek());
  for (const k of ['lib', 'side', 'dock'] as PanelKey[]) if (e[k]) d[k].p = 'rail';
  return d;
}
const picked = () => { try { return localStorage.getItem(KEY) !== null; } catch { return true; } };
function load(): Layout {
  const d = picked() ? defaults() : fitted();
  try {
    const s = JSON.parse(localStorage.getItem(KEY) || '{}');
    for (const k of ['lib', 'side', 'dock'] as PanelKey[]) if (s[k]) d[k].p = s[k].p === 'rail' ? 'rail' : 'dock';
  } catch { /* first start */ }
  // Screen 55: a small window starts with the dock as a strip. Kept at once, so the layout is then the user's.
  if (smallFirstStart) {
    d.dock.p = 'rail';
    try { localStorage.setItem(KEY, JSON.stringify(d)); } catch { /* storage off */ }
  }
  return d;
}

export const layout = signal<Layout>(load());
/** Where a pane shows. Every pane is docked while arranging. */
export const placeOf = (k: PanelKey): Place => (arranging.value ? 'dock' : forced(k) ? 'rail' : layout.value[k].p);
/** The railed panel slid out over the plot, and the section clicked. */
export const fly = signal<{ k: PanelKey; sec: string } | null>(null);
effect(() => { const o = outs.value, f = fly.peek(); if (f && o[f.k]) fly.value = null; });

// Until a layout is picked the panels follow the window.
if (typeof addEventListener === 'function') addEventListener('resize', () => {
  winSize.value = { w: innerWidth || 1600, h: innerHeight || 900 };
  if (picked()) return;
  const n = fitted(), l = layout.peek();
  if ((['lib', 'side', 'dock'] as PanelKey[]).some(k => n[k].p !== l[k].p)) { fly.value = null; layout.value = n; }
});
/** Back to the start layout for this window. */
export function resetLayout() {
  try { localStorage.removeItem(KEY); } catch { /* storage off */ }
  (['lib', 'side', 'dock'] as PanelKey[]).forEach(closePart);
  fly.value = null; layout.value = fitted(); resetPaneSizes(); onLayoutReset.forEach(f => f());
}

function put(k: PanelKey, s: Partial<Spot>) {
  layout.value = { ...layout.value, [k]: { ...layout.value[k], ...s } };
  try { localStorage.setItem(KEY, JSON.stringify(layout.value)); } catch { /* storage off */ }
}
export function place(k: PanelKey, p: Place) {
  closePart(k);
  put(k, { p });
  if (fly.value?.k === k) fly.value = null;
}

/** Grid columns and rows for the app, from where each panel is. */
export function gridStyle() {
  const f = fitted_();
  return `grid-template-columns:${f.lib}px minmax(0,1fr) ${f.side}px;grid-template-rows:34px ${toolH()}px minmax(0,1fr) ${f.dock}px 26px`;
}

/** The two buttons on a docked panel's head: to the edge, own window. */
export function DockBtns({ k }: { k: PanelKey }) {
  return (
    <span class="dkb">
      {k === 'lib' && <button class="fold" title="Fold to a rail" onClick={() => (libMini.value = true)}>«</button>}
      <button title="To the edge" onClick={() => place(k, 'rail')}><Ico n={`edge${EDGE[k]}` as 'edgel'} /></button>
      <PopBtn part={k} cls="" />
    </span>
  );
}

/** Head bar on the left and right panels. In a slide-out the edge button docks it back. `own`: in its own window. */
/** The buttons of a side pane, by where it is. */
export function PBtns({ k, out = false, own = false }: { k: PanelKey; out?: boolean; own?: boolean }) {
  if (!own && !out) return <DockBtns k={k} />;
  return <span class="dkb">{!own && !forced(k) && <button title="Dock" onClick={() => place(k, 'dock')}><Ico n="dockin" /></button>}<PopBtn part={k} cls="" /></span>;
}
export function PHead({ k, name, out = false, own = false }: { k: PanelKey; name: string; out?: boolean; own?: boolean }) {
  return (
    <div class="phead"><span>{name}</span>
      <PBtns k={k} out={out} own={own} />
    </div>
  );
}

/** A panel on its edge rail: one name per section. Click slides it out, drag pulls it out into its own window. While it
 *  has one, a click brings that forward. */
export function Rail({ k, names, onPick }: { k: PanelKey; names: string[]; onPick?: (n: string) => void }) {
  const f = fly.value, own = !!outs.value[k];
  const pick = (n: string) => { onPick?.(n); if (own) openPart(k); else fly.value = f && f.k === k && f.sec === n ? null : { k, sec: n }; };
  const down = (n: string) => (e: PointerEvent) => {
    const far = (m: PointerEvent) => Math.abs(m.clientX - e.clientX) + Math.abs(m.clientY - e.clientY) >= 10;
    const cl = (m: PointerEvent) => {
      removeEventListener('pointerup', cl);
      if (own || !far(m)) pick(n); else { onPick?.(n); openPart(k, { x: m.screenX - 40, y: m.screenY - 14 }); }
    };
    addEventListener('pointerup', cl);
  };
  const on = (n: string) => !!f && f.k === k && f.sec === n;
  if (k === 'dock') return (
    <div class="dock rail b">
      {names.map(n => <span key={n} class={`rt ${on(n) ? 'on' : ''}`} onPointerDown={down(n)}>{n}</span>)}
      {!own && <span class="rr">Drag a name out for its own window</span>}
      <span class={`dkb ${own ? 'own' : ''}`}>{!own && !forced(k) && <button title="Dock" onClick={() => place(k, 'dock')}><Ico n="dockin" /></button>}<PopBtn part={k} cls="" /></span>
    </div>
  );
  return (
    <div class={`${k} rail`}>
      {own && <span class="dkb"><PopBtn part={k} cls="" /></span>}
      {names.map(n => <span key={n} class={`rt ${on(n) ? 'on' : ''}`} onPointerDown={down(n)}><b>{n}</b></span>)}
    </div>
  );
}

/** A railed panel slid out over the plot, scrolled to the section clicked. */
export function Flyout({ k, children }: { k: PanelKey; children: ComponentChildren }) {
  const f = fly.value; if (!f || f.k !== k || placeOf(k) !== 'rail' || outs.value[k]) return null;
  const g = fitted_(), lw = g.lib, sw = g.side;
  const style = k === 'lib' ? `left:${S().rail}px;top:${TOP_()}px;bottom:${BOTTOM + g.dock}px;width:${S().lib}px`
    : k === 'side' ? `right:${S().rail}px;top:${TOP_()}px;bottom:${BOTTOM + g.dock}px;width:${S().side}px`
      : `left:${lw}px;right:${sw}px;bottom:${BOTTOM + S().rail}px;height:${Math.min(flyDock(), winSize.value.h - TOP_() - SIZE.rail - BOTTOM)}px`;
  return (
    <div class={`flyout ${EDGE[k]}`} style={style} ref={el => { if (el && k !== 'dock') scrollToSec(el, f.sec); }}>{children}</div>
  );
}

/** The most a pane may be dragged to here: what more would only be kept and never seen. */
function roomFor(k: PanelKey) {
  const f = fitted_(), { w, h } = winSize.peek();
  if (k !== 'dock') return Math.max(200, w - (k === 'lib' ? f.side : f.lib) - MID_W);
  const s = headSize.peek(), plot = Math.max(PLOT_MIN, Math.min(PLOT_WANT, s.plot));
  return Math.max(90, h - TOP_() - BOTTOM - (f.fold ? s.folded : s.full) - plot);
}

/** Drag strip on a docked pane's inner edge (BetterSPICE Resizer.tsx): drag sizes it, double-click resets it, arrow
 *  keys nudge it 16 px. Sizes are kept. */
export function Resizer({ k }: { k: PanelKey }) {
  const side = k === 'lib' ? 'right' : k === 'side' ? 'left' : 'top';
  const x = side !== 'top', sign = k === 'lib' ? 1 : -1;
  const label = k === 'lib' ? 'Resize left pane' : k === 'side' ? 'Resize right pane' : 'Resize bottom dock';
  const down = (e: PointerEvent) => {
    if (e.button !== 0) return;
    e.preventDefault();
    const el = e.currentTarget as HTMLElement, p0 = x ? e.clientX : e.clientY, s0 = fitted_()[k];
    el.classList.add('on'); document.body.classList.add(x ? 'resizing-x' : 'resizing-y');
    const top = roomFor(k), mv = (m: PointerEvent) => setPaneSize(k, Math.min(top, s0 + sign * ((x ? m.clientX : m.clientY) - p0)));
    const up = () => { el.classList.remove('on'); document.body.classList.remove('resizing-x', 'resizing-y'); removeEventListener('pointermove', mv); removeEventListener('pointerup', up); };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  };
  const key = (e: KeyboardEvent) => {
    const grow = x ? (e.key === 'ArrowRight' ? sign : e.key === 'ArrowLeft' ? -sign : 0) : (e.key === 'ArrowUp' ? 1 : e.key === 'ArrowDown' ? -1 : 0);
    if (!grow) return;
    e.preventDefault(); setPaneSize(k, Math.min(roomFor(k), fitted_()[k] + grow * 16));
  };
  return <div class={`rsz rsz-${side}`} role="separator" aria-orientation={x ? 'vertical' : 'horizontal'} aria-label={label} title={label}
    tabIndex={0} aria-valuenow={fitted_()[k]} onPointerDown={down as never} onDblClick={() => setPaneSize(k, null)} onKeyDown={key as never} />;
}
