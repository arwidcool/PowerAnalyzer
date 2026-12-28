// The graph, the top bar, the panels and the monitor in windows of their own. The window shows the same live parts of this app (drawn there by
// shell/popout.tsx), so nothing is connected or measured twice. Closing it puts the part back.
import { signal } from '@preact/signals';
import { options } from 'preact';
import { showToast } from './ui';

export type Part = 'plot' | 'bar' | 'lib' | 'side' | 'dock' | 'mon' | 'guide';
export const PARTS: Part[] = ['plot', 'bar', 'lib', 'side', 'dock', 'mon', 'guide'];
export const outs = signal<Record<Part, Window | null>>({ plot: null, bar: null, lib: null, side: null, dock: null, mon: null, guide: null });
export const PART_NAME: Record<Part, string> = { plot: 'Graph', bar: 'Controls', lib: 'Instrument', side: 'Readings', dock: 'Bottom panel', mon: 'Monitor', guide: 'Guide' };
const SIZES: Record<Exclude<Part, 'plot' | 'bar'>, [number, number]> = { lib: [320, 760], side: [360, 760], dock: [1000, 340], mon: [360, 420], guide: [900, 860] };
/** The document used last: messages and menus show there. */
export const activeDoc = signal<Document>(document);
export const partDoc = (p: Part): Document => outs.value[p]?.document ?? document;
/** The window an element is in. */
export const winOf = (e: Node | null | undefined): Window & typeof globalThis => (e?.ownerDocument?.defaultView ?? window) as Window & typeof globalThis;

const place = (p: Part) => {
  try { const v = JSON.parse(localStorage.getItem('pa.out.' + p) || ''); if (v.w > 200 && v.h > 80) return v as { x: number; y: number; w: number; h: number }; } catch { /* first time */ }
  if (p !== 'plot' && p !== 'bar') return { x: screenX + 120, y: screenY + 120, w: SIZES[p][0], h: SIZES[p][1] };
  return p === 'plot' ? { x: screenX + 80, y: screenY + 80, w: 1200, h: 720 } : { x: screenX + 40, y: screenY + 40, w: Math.min(1640, screen.availWidth - 80), h: 142 };
};
/** Height of the bar in the main window: two rows on a narrow one. */
export const barHeight = signal(142);
/** Height of the bar's window before a card in it needed more. */
let barH = 0;
export function barRoom(h: number) {
  const w = outs.peek().bar; if (!w) return;
  if (h > w.innerHeight && !barH) { barH = w.innerHeight; w.resizeBy(0, h - w.innerHeight); }
  else if (!h && barH) { w.resizeBy(0, barH - w.innerHeight); barH = 0; }
}
function savePlace(p: Part, w: Window) {
  try { localStorage.setItem('pa.out.' + p, JSON.stringify({ x: w.screenX, y: w.screenY, w: w.innerWidth, h: p === 'bar' && barH ? barH : w.innerHeight })); } catch { /* storage off */ }
}

const FORWARD = ['pointerdown', 'pointermove', 'pointerup', 'pointercancel', 'mousedown', 'mouseup', 'keydown', 'keyup', 'click'];
/** The app listens on its main window. What reaches the top of the new window unhandled is passed on. */
function forward(w: Window) {
  for (const t of FORWARD) w.addEventListener(t, e => {
    if (t === 'pointerdown' || t === 'keydown') activeDoc.value = w.document;
    const c = new (e.constructor as new (t: string, o: unknown) => Event)(e.type, e);
    Object.defineProperty(c, 'target', { get: () => e.target });
    if (e.defaultPrevented) c.preventDefault();
    document.documentElement.dispatchEvent(c);
    if (c.defaultPrevented) e.preventDefault();
  });
  w.document.addEventListener('contextmenu', e => { if (!(e.target as HTMLElement).closest('input, textarea')) e.preventDefault(); }, true);
}
/** The same styles and theme, kept the same. */
function dress(w: Window) {
  const d = w.document, copy = () => {
    d.head.querySelectorAll('[data-from]').forEach(e => e.remove());
    document.head.querySelectorAll('style, link[rel=stylesheet]').forEach(e => {
      const c = d.importNode(e, true) as HTMLLinkElement; c.setAttribute('data-from', '');
      if (c.href) c.setAttribute('href', new URL((e as HTMLLinkElement).getAttribute('href')!, document.baseURI).href);
      d.head.appendChild(c);
    });
  };
  const attrs = () => { for (const a of [...document.documentElement.attributes]) d.documentElement.setAttribute(a.name, a.value); };
  copy(); attrs();
  const m = new MutationObserver(copy), n = new MutationObserver(attrs);
  m.observe(document.head, { childList: true, subtree: true, characterData: true }); n.observe(document.documentElement, { attributes: true });
  return () => { m.disconnect(); n.disconnect(); };
}

/** `at`: where on the screen, else where it was last. */
export function openPart(p: Part, at?: { x: number; y: number }) {
  const now = outs.peek()[p]; if (now && !now.closed) { now.focus(); return; }
  const s = { ...place(p), ...at }, w = window.open('', 'pa-' + p, `popup,width=${s.w},height=${s.h},left=${s.x},top=${s.y}`);
  if (!w) { showToast('Window blocked. Allow pop-ups for this page.', 6000, { kind: 'error' }); return; }
  w.document.open(); w.document.write('<!doctype html><html><head><meta charset="utf-8"></head><body></body></html>'); w.document.close();
  w.document.title = `PowerAnalyzer ${PART_NAME[p].toLowerCase()}`;
  const undress = dress(w); forward(w);
  w.addEventListener('pagehide', () => { savePlace(p, w); undress(); if (p === 'bar') barH = 0; if (activeDoc.peek() === w.document) activeDoc.value = document; outs.value = { ...outs.peek(), [p]: null }; });
  w.document.addEventListener('visibilitychange', wake);
  outs.value = { ...outs.peek(), [p]: w };
}
export const closePart = (p: Part) => outs.peek()[p]?.close();
export const togglePart = (p: Part) => (outs.peek()[p] ? closePart(p) : openPart(p));

/* Frames: a main window that is covered or minimised gets none, so a visible window of ours gives them. */
let ids = 0; const due = new Map<number, FrameRequestCallback>();
function ask(id: number) {
  const o = outs.peek(), w = document.hidden ? PARTS.map(p => o[p]).find(x => x && !x.closed && !x.document.hidden) ?? window : window;
  w.requestAnimationFrame(t => { const f = due.get(id); due.delete(id); f?.(t); });
}
export function nextFrame(f: FrameRequestCallback): number { const id = ++ids; due.set(id, f); ask(id); return id; }
export const cancelFrame = (id: number) => { due.delete(id); };
/** Frames asked of a window that went out of sight are asked again of one in sight. */
function wake() { for (const id of [...due.keys()]) ask(id); }
document.addEventListener('visibilitychange', wake);
options.requestAnimationFrame = f => { const id = nextFrame(() => { clearTimeout(t); f(); }), t = setTimeout(() => { cancelFrame(id); f(); }, 100); };

addEventListener('pointerdown', e => { if (e.target instanceof Node && e.target.ownerDocument === document) activeDoc.value = document; }, true);
addEventListener('pagehide', () => { PARTS.forEach(closePart); });
