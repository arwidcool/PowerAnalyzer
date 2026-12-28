// F1: what the pointer, or the keyboard focus, is on, and the guide opened at the section that explains it. The map is
// part of the guide's data (manual/helpmap.mjs), so this holds only the tracking and the look-up.
import { outs, PARTS, type Part } from '@/state/popout';
import { paneGeo } from '../plot';
import { loadGuide } from './data';
import { helpFor, resolveId, type El, type GuideLib } from './lib';
import { openGuide, guideEsc, guideShown, guideBack, guideForward, guideNav, closeGuide } from './state';

interface Ptr { doc: Document; x: number; y: number; t: number }
let ptr: Ptr | null = null, focused: { el: Element; t: number } | null = null;
/** F1 follows the focus after a key, the pointer after the mouse. */
let last: 'mouse' | 'key' = 'mouse', byKey = false;
const tracked = new WeakSet<Document>();
const isEl = (t: unknown): t is Element => (t as Node | null)?.nodeType === 1;
export function trackDoc(d: Document) {
  if (tracked.has(d)) return;
  tracked.add(d);
  d.addEventListener('mousemove', e => { ptr = { doc: d, x: e.clientX, y: e.clientY, t: performance.now() }; last = 'mouse'; }, { capture: true, passive: true });
  d.addEventListener('mousedown', () => { last = 'mouse'; }, true);
  d.addEventListener('keydown', e => { if (e.key === 'F1') { byKey = true; setTimeout(() => { byKey = false; }, 0); } else last = 'key'; }, true);
  d.addEventListener('focusin', e => { if (isEl(e.target)) focused = { el: e.target, t: performance.now() }; }, true);
  d.documentElement.addEventListener('mouseleave', () => { if (ptr?.doc === d) ptr = null; });
}

export interface Target { el: Element | null; x: number; y: number; doc: Document }
export function pickTarget(): Target {
  let el: Element | null = null, x = 0, y = 0, doc: Document = document;
  const own = (ptr?.doc ?? document).activeElement, active = own && own.tagName !== 'BODY' ? own : document.activeElement;
  const control = !!active && active.tagName !== 'BODY' && active.tagName !== 'CANVAS';
  let viaFocus = control && (last === 'key' || (!!focused && !!ptr && focused.t > ptr.t));
  if (!viaFocus && ptr) { doc = ptr.doc; x = ptr.x; y = ptr.y; el = doc.elementFromPoint(x, y); }
  if (!el && control) { el = active; viaFocus = true; }
  if (el && viaFocus) { doc = el.ownerDocument; const r = el.getBoundingClientRect(); x = r.left + r.width / 2; y = r.top + r.height / 2; }
  return { el, x, y, doc };
}
const partOf = (d: Document): Part | null => PARTS.find(p => outs.peek()[p]?.document === d) ?? null;

/** The track of the plot under a point. */
function plotHelp(l: GuideLib, el: Element, x: number, y: number): string | null {
  const cv = el.closest('.plot-in')?.querySelector('canvas'); if (!cv) return null;
  const cy = y - cv.getBoundingClientRect().top, g = paneGeo(cv).find(p => cy >= p.top - 14 && cy <= p.top + p.ph);
  const k = g && Object.keys(l.plot).find(k => g.label.toUpperCase().startsWith(k));
  void x; return k ? l.plot[k] : null;
}
export function helpAt(l: GuideLib, t: Target): { to: string; rule: string } | null {
  if (!t.el) return null;
  if (t.el.tagName === 'CANVAS' || t.el.classList.contains('plot-in')) { const p = plotHelp(l, t.el, t.x, t.y); if (p) return { to: p, rule: 'plot' }; }
  return helpFor(l, t.el as unknown as El);
}
/** Open the guide for one thing. The pointer over the guide itself puts the cursor in its search. */
export async function guideFor(t: Target) {
  const self = t.el?.closest('.guide-root');
  if (self) { const f = self.querySelector<HTMLInputElement>('input[type=search]'); f?.focus(); f?.select(); return; }
  openGuide(undefined, partOf(t.doc));
  if (!t.el) return;
  try { const l = await loadGuide(), h = helpAt(l, t); if (h) openGuide(resolveId(l, h.to), partOf(t.doc)); } catch { /* the guide says that it did not load */ }
}
/** Help > Guide opens it where it was, F1 at the thing pointed at. */
export const helpCommand = () => { if (byKey) void guideFor(pickTarget()); else openGuide(); };
export const guideForEl = (el: Element) => void guideFor({ el, x: 0, y: 0, doc: el.ownerDocument });

trackDoc(document);
outs.subscribe(o => { for (const p of PARTS) { const d = o[p]?.document; if (d) trackDoc(d); } });
addEventListener('keydown', e => {
  if (e.key === 'Escape' && guideEsc.f && (e.target as Element | null)?.closest?.('.guide-root')) { e.preventDefault(); e.stopImmediatePropagation(); guideEsc.f(); return; }
  if (!e.altKey || e.ctrlKey || e.metaKey || e.shiftKey || (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') || !guideShown.peek()) return;
  if ((e.target as Element | null)?.closest?.('input, textarea, select')) return;
  e.preventDefault(); e.stopPropagation();
  if (e.key === 'ArrowLeft') guideBack(); else guideForward();
}, true);
/** For manual/f1walk.mjs. */
(globalThis as Record<string, unknown>).__paHelp = { load: loadGuide, helpAt, resolveId, nav: () => guideNav.peek().id, close: closeGuide };
