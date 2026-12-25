// Docking, from the approved mockup screens 31-33 (round 7): every panel (left, right, bottom) is docked, sent to
// its edge rail, or floats as a window. A railed panel slides out over the plot when its name is clicked. A floating
// panel docks again when dropped on its edge or on the matching square of the drop targets. The layout is kept.
import { outs, barHeight } from '@/state/popout';
import { readoutLayout, libMini } from '@/state/ui';
import { smallFirstStart } from '@/state/firstStart';
import { edgesFor } from '@/state/fitpanes';
import { signal } from '@preact/signals';
import type { ComponentChildren } from 'preact';
import { Ico } from './icons';

export type PanelKey = 'lib' | 'side' | 'dock';
export type Place = 'dock' | 'rail' | 'float';
type Spot = { p: Place; x: number; y: number; w: number; h: number };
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
export function setPaneSize(k: PanelKey, v: number | null) {
  paneSize.value = { ...paneSize.value, [k]: v === null ? SIZE[k] : clampSize(k, v) };
  try { localStorage.setItem(SIZE_KEY, JSON.stringify(paneSize.value)); } catch { /* storage off */ }
}
export function resetPaneSizes() { (['lib', 'side', 'dock'] as PanelKey[]).forEach(k => setPaneSize(k, null)); }
/** The default dock is lower in a low window, so all tracks of the plot stay in sight. */
const lowDock = () => Math.max(150, Math.min(SIZE.dock, SIZE.dock - (900 - (innerHeight || 900)) / 2));
const S = () => { const p = paneSize.value; return { lib: clampSize('lib', p.lib), side: clampSize('side', p.side), dock: clampSize('dock', p.dock === SIZE.dock ? lowDock() : p.dock), rail: SIZE.rail }; };
const EDGE: Record<PanelKey, 'l' | 'r' | 'b'> = { lib: 'l', side: 'r', dock: 'b' };

function defaults(): Layout {
  const W = window.innerWidth || 1600;
  return {
    lib: { p: 'dock', x: 70, y: 140, w: S().lib, h: 620 },
    side: { p: 'dock', x: Math.max(40, W - 440), y: 140, w: S().side, h: 620 },
    dock: { p: 'dock', x: 70, y: 330, w: 560, h: 236 },
  };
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
    for (const k of ['lib', 'side', 'dock'] as PanelKey[]) if (s[k] && ['dock', 'rail', 'float'].includes(s[k].p)) {
      d[k] = { ...d[k], ...s[k] };
      if (!(d[k].w >= 200 && d[k].h >= 100)) { d[k].w = defaults()[k].w; d[k].h = defaults()[k].h; }
    }
  } catch { /* first start */ }
  // Screen 55: a small window starts with the dock as a strip. Kept at once, so the layout is then the user's.
  if (smallFirstStart) {
    d.dock.p = 'rail';
    try { localStorage.setItem(KEY, JSON.stringify(d)); } catch { /* storage off */ }
  }
  return d;
}

export const layout = signal<Layout>(load());
/** The railed panel slid out over the plot, and the section clicked. */
export const fly = signal<{ k: PanelKey; sec: string } | null>(null);
/** The panel being dragged and whether it would dock where it is now. */
export const drag = signal<{ k: PanelKey; dock: boolean } | null>(null);

// Until a layout is picked the panels follow the window.
if (typeof addEventListener === 'function') addEventListener('resize', () => {
  if (picked()) return;
  const n = fitted(), l = layout.peek();
  if ((['lib', 'side', 'dock'] as PanelKey[]).some(k => n[k].p !== l[k].p)) { fly.value = null; layout.value = n; }
});
/** Back to the start layout for this window. */
export function resetLayout() {
  try { localStorage.removeItem(KEY); } catch { /* storage off */ }
  fly.value = null; layout.value = fitted(); resetPaneSizes();
}

function put(k: PanelKey, s: Partial<Spot>) {
  layout.value = { ...layout.value, [k]: { ...layout.value[k], ...s } };
  try { localStorage.setItem(KEY, JSON.stringify(layout.value)); } catch { /* storage off */ }
}
export function place(k: PanelKey, p: Place) {
  put(k, { p });
  if (fly.value?.k === k) fly.value = null;
}

/** Grid columns and rows for the app, from where each panel is. */
export function gridStyle() {
  const L = layout.value, w = (k: PanelKey, full: number) => (L[k].p === 'dock' ? full : L[k].p === 'rail' ? S().rail : 0);
  return `grid-template-columns:${w('lib', libMini.value ? 52 : S().lib)}px minmax(0,1fr) ${w('side', S().side)}px;` +
    `grid-template-rows:34px ${toolH()}px minmax(0,1fr) ${w('dock', S().dock)}px 26px`;
}

const W = () => document.querySelector('.win')?.getBoundingClientRect() ?? new DOMRect(0, 0, innerWidth, innerHeight);
/** Centre of the drop targets: the middle of the plot area. */
function compassAt() {
  const r = W(), L = layout.value, lw = L.lib.p === 'rail' ? S().rail : L.lib.p === 'dock' ? S().lib : 0;
  const sw = L.side.p === 'rail' ? S().rail : L.side.p === 'dock' ? S().side : 0;
  return { x: lw + (r.width - lw - sw) / 2, y: TOP_() + (r.height - TOP_() - BOTTOM) / 2 };
}
const SQ: Record<'l' | 'r' | 'b', [number, number]> = { l: [-38, 0], r: [38, 0], b: [0, 38] };

/** Drag a floating panel by its head (or a rail name out into a float). Dropping on its edge docks it. */
export function startDrag(k: PanelKey, e: PointerEvent, grab?: [number, number]) {
  e.preventDefault();
  const r = W(), s = layout.value[k];
  const [gx, gy] = grab ?? [e.clientX - r.left - s.x, e.clientY - r.top - s.y];
  if (s.p !== 'float') { fly.value = null; put(k, { p: 'float', x: e.clientX - r.left - gx, y: e.clientY - r.top - gy }); }
  drag.value = { k, dock: false };
  const move = (m: PointerEvent) => {
    const x = m.clientX - r.left, y = m.clientY - r.top, c = compassAt(), [dx, dy] = SQ[EDGE[k]];
    const onSq = Math.abs(x - c.x - dx) <= 18 && Math.abs(y - c.y - dy) <= 18;
    const nearEdge = EDGE[k] === 'l' ? x < 60 : EDGE[k] === 'r' ? x > r.width - 60 : y > r.height - BOTTOM - 60;
    put(k, { x: Math.max(0, Math.min(r.width - 80, x - gx)), y: Math.max(TOP_(), Math.min(r.height - 60, y - gy)) });
    drag.value = { k, dock: onSq || nearEdge };
  };
  const up = () => {
    removeEventListener('pointermove', move); removeEventListener('pointerup', up);
    if (drag.value?.dock) place(k, 'dock');
    drag.value = null;
  };
  addEventListener('pointermove', move); addEventListener('pointerup', up);
}

/** The two buttons on a docked panel's head: to the edge, float. */
export function DockBtns({ k }: { k: PanelKey }) {
  return (
    <span class="dkb">
      {k === 'lib' && <button class="fold" title="Fold to a rail" onClick={() => (libMini.value = true)}>«</button>}
      <button title="To the edge" onClick={() => place(k, 'rail')}><Ico n={`edge${EDGE[k]}` as 'edgel'} /></button>
      <button title="Float" onClick={() => place(k, 'float')}><Ico n="float" /></button>
    </span>
  );
}

/** Head bar on the left and right panels. In a slide-out the edge button docks it back. */
export function PHead({ k, name, out = false }: { k: PanelKey; name: string; out?: boolean }) {
  return (
    <div class="phead"><span>{name}</span>
      {out
        ? <span class="dkb"><button title="Dock" onClick={() => place(k, 'dock')}><Ico n="dockin" /></button>
          <button title="Float" onClick={() => place(k, 'float')}><Ico n="float" /></button></span>
        : <DockBtns k={k} />}
    </div>
  );
}

/** A panel on its edge rail: one name per section. Click slides it out, drag pulls it out as a window. */
export function Rail({ k, names, onPick }: { k: PanelKey; names: string[]; onPick?: (n: string) => void }) {
  const f = fly.value;
  const pick = (n: string) => { onPick?.(n); fly.value = f && f.k === k && f.sec === n ? null : { k, sec: n }; };
  const down = (n: string) => (e: PointerEvent) => {
    const x0 = e.clientX, y0 = e.clientY;
    const mv = (m: PointerEvent) => {
      if (Math.abs(m.clientX - x0) + Math.abs(m.clientY - y0) < 10) return;
      removeEventListener('pointermove', mv); removeEventListener('pointerup', cl);
      onPick?.(n); startDrag(k, m, [40, 14]);
    };
    const cl = () => { removeEventListener('pointermove', mv); removeEventListener('pointerup', cl); pick(n); };
    addEventListener('pointermove', mv); addEventListener('pointerup', cl);
  };
  const on = (n: string) => !!f && f.k === k && f.sec === n;
  if (k === 'dock') return (
    <div class="dock rail b">
      {names.map(n => <span key={n} class={`rt ${on(n) ? 'on' : ''}`} onPointerDown={down(n)}>{n}</span>)}
      <span class="rr">Drag a name out to float it</span>
      <span class="dkb"><button title="Dock" onClick={() => place(k, 'dock')}><Ico n="dockin" /></button></span>
    </div>
  );
  return (
    <div class={`${k} rail`}>
      {names.map(n => <span key={n} class={`rt ${on(n) ? 'on' : ''}`} onPointerDown={down(n)}><b>{n}</b></span>)}
    </div>
  );
}

/** A railed panel slid out over the plot, scrolled to the section clicked. */
export function Flyout({ k, children }: { k: PanelKey; children: ComponentChildren }) {
  const f = fly.value; if (!f || f.k !== k || layout.value[k].p !== 'rail') return null;
  const L = layout.value, lw = L.lib.p === 'rail' ? S().rail : L.lib.p === 'dock' ? S().lib : 0;
  const sw = L.side.p === 'rail' ? S().rail : L.side.p === 'dock' ? S().side : 0;
  const style = k === 'lib' ? `left:${S().rail}px;top:${TOP_()}px;bottom:${BOTTOM + (L.dock.p === 'dock' ? S().dock : L.dock.p === 'rail' ? S().rail : 0)}px;width:${S().lib}px`
    : k === 'side' ? `right:${S().rail}px;top:${TOP_()}px;bottom:${BOTTOM + (L.dock.p === 'dock' ? S().dock : L.dock.p === 'rail' ? S().rail : 0)}px;width:${S().side}px`
      : `left:${lw}px;right:${sw}px;bottom:${BOTTOM + S().rail}px;height:${S().dock}px`;
  return (
    <div class={`flyout ${EDGE[k]}`} style={style} ref={el => {
      if (!el || k === 'dock') return;
      const h = [...el.querySelectorAll('h2,h3')].find(x => x.textContent?.startsWith(f.sec)) as HTMLElement | undefined;
      const sec = h?.closest('.sec,.panel') as HTMLElement | null;
      const body = el.querySelector('.lib,.side') as HTMLElement | null;
      if (body && sec && body.dataset.at !== f.sec) { body.scrollTop = sec.offsetTop - 30; body.dataset.at = f.sec; }
    }}>{children}</div>
  );
}

/** A floating panel: a window over the app, moved by its head, resized at its corner. */
export function FloatWin({ k, name, children }: { k: PanelKey; name: string; children: ComponentChildren }) {
  const s = layout.value[k]; if (s.p !== 'float') return null;
  return (
    <div class={`floatwin ${drag.value?.k === k ? 'moving' : ''}`} style={`left:${s.x}px;top:${s.y}px;width:${s.w}px;height:${s.h}px`}
      ref={el => {
        if (!el || (el as HTMLElement & { _ro?: ResizeObserver })._ro) return;
        const ro = new ResizeObserver(() => { const b = el.getBoundingClientRect(); if (b.width >= 200 && b.height >= 100 && Math.abs(b.width - s.w) + Math.abs(b.height - s.h) > 2 && !drag.value) put(k, { w: Math.round(b.width), h: Math.round(b.height) }); });
        ro.observe(el); (el as HTMLElement & { _ro?: ResizeObserver })._ro = ro;
      }}>
      <div class="fhead" onPointerDown={e => { if (!(e.target as HTMLElement).closest('button')) startDrag(k, e as unknown as PointerEvent); }}>
        <span>{name}</span>
        <span class="dkb"><button title="Dock" onClick={() => place(k, 'dock')}><Ico n="dockin" /></button>
          <button title="To the edge" onClick={() => place(k, 'rail')}>×</button></span>
      </div>
      <div class="fbody">{children}</div>
    </div>
  );
}

/** While a panel is dragged: the drop targets, and the area where it lands when it would dock. */
export function DropTargets() {
  const d = drag.value; if (!d) return null;
  const c = compassAt(), e = EDGE[d.k], L = layout.value;
  const lane = e === 'l' ? `left:0;top:${TOP_()}px;bottom:${BOTTOM}px;width:${S().lib}px`
    : e === 'r' ? `right:0;top:${TOP_()}px;bottom:${BOTTOM}px;width:${S().side}px`
      : `left:${L.lib.p === 'dock' ? S().lib : L.lib.p === 'rail' ? S().rail : 0}px;right:${L.side.p === 'dock' ? S().side : L.side.p === 'rail' ? S().rail : 0}px;bottom:${BOTTOM}px;height:${S().dock}px`;
  return (
    <>
      {d.dock && <div class="droplane" style={lane}></div>}
      <div class="compass" style={`left:${c.x}px;top:${c.y}px`}>
        {(['t', 'l', 'c', 'r', 'b'] as const).map(q => <i key={q} class={`${q} ${q === e ? (d.dock ? 'on' : 'home') : 'off'}`}></i>)}
      </div>
    </>
  );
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
    const el = e.currentTarget as HTMLElement, p0 = x ? e.clientX : e.clientY, s0 = S()[k];
    el.classList.add('on'); document.body.classList.add(x ? 'resizing-x' : 'resizing-y');
    const mv = (m: PointerEvent) => setPaneSize(k, s0 + sign * ((x ? m.clientX : m.clientY) - p0));
    const up = () => { el.classList.remove('on'); document.body.classList.remove('resizing-x', 'resizing-y'); removeEventListener('pointermove', mv); removeEventListener('pointerup', up); };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  };
  const key = (e: KeyboardEvent) => {
    const grow = x ? (e.key === 'ArrowRight' ? sign : e.key === 'ArrowLeft' ? -sign : 0) : (e.key === 'ArrowUp' ? 1 : e.key === 'ArrowDown' ? -1 : 0);
    if (!grow) return;
    e.preventDefault(); setPaneSize(k, S()[k] + grow * 16);
  };
  return <div class={`rsz rsz-${side}`} role="separator" aria-orientation={x ? 'vertical' : 'horizontal'} aria-label={label} title={label}
    tabIndex={0} aria-valuenow={S()[k]} onPointerDown={down as never} onDblClick={() => setPaneSize(k, null)} onKeyDown={key as never} />;
}
