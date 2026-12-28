// Where the guide is shown and where it is open. One view (Guide.tsx), three places: a panel over the window, a tab
// of the bottom panel, a window of its own. Its text loads on first use (data.ts), none of it at the start.
import { signal, computed, effect, untracked } from '@preact/signals';
import { outs, openPart, closePart, type Part } from '@/state/popout';
import { layout, place, paneSize, setPaneSize } from '../Dock';
import { shown } from '@/state/arrangeStore';

export type GuidePlace = 'float' | 'dock' | 'popout';
const KEY = 'pa.guide', automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
const read = () => { try { return automated ? null : localStorage.getItem(KEY); } catch { return null; } };
/** Where F1 opens it. Its own window is a state, not a setting. */
export const guideMode = signal<'float' | 'dock'>(read() === 'dock' ? 'dock' : 'float');
effect(() => { const v = guideMode.value; if (!automated && v !== (read() ?? 'float')) try { localStorage.setItem(KEY, v); } catch { /* this session only */ } });
export const guideFloat = signal(false);
/** The Guide tab of the bottom panel: there, and in front. */
export const guideTab = signal(false);
export const guideFront = signal(false);
/** The window the panel is in: null = the main one, else the part that has a window of its own. */
export const guideHost = signal<Part | null>(null);
export const guidePlace = computed<GuidePlace>(() => (outs.value.guide ? 'popout' : guideMode.value));
export const guideShown = computed(() => !!outs.value.guide || guideFloat.value || (guideTab.value && guideFront.value));
// Another tab of the bottom panel comes to the front.
{ let first = true; effect(() => { shown.value; if (!first) untracked(() => { guideFront.value = false; }); first = false; }); }

/** The section on screen: "toc" is the contents. n changes on every jump, so the same place scrolls again. */
export const guideNav = signal<{ id: string; n: number }>({ id: 'toc', n: 0 });
const hist = signal<{ ids: string[]; pos: number }>({ ids: ['toc'], pos: 0 });
export const canBack = computed(() => hist.value.pos > 0);
export const canForward = computed(() => hist.value.pos < hist.value.ids.length - 1);
export const guideQuery = signal('');
export function guideGo(id: string, push = true) {
  const h = hist.peek();
  if (push && h.ids[h.pos] !== id) { const ids = [...h.ids.slice(0, h.pos + 1), id].slice(-80); hist.value = { ids, pos: ids.length - 1 }; }
  guideNav.value = { id, n: guideNav.peek().n + 1 };
}
const walk = (d: number) => { const h = hist.peek(), p = h.pos + d; if (p < 0 || p >= h.ids.length) return; hist.value = { ...h, pos: p }; guideGo(h.ids[p], false); };
export const guideBack = () => walk(-1);
export const guideForward = () => walk(1);

/** What Esc does inside the guide. Dialogs listen for Esc on the whole window, so the guide has to be asked first (context.ts). */
export const guideEsc: { f: (() => void) | null } = { f: null };

/** Show the guide, at section `id` when given. `from`: the part whose own window asked, the panel opens there. */
export function openGuide(id?: string, from: Part | null = null) {
  if (id) { guideGo(id); guideQuery.value = ''; }
  const own = outs.peek().guide;
  if (own) { own.focus(); return; }
  const phone = document.documentElement.classList.contains('ph');
  if (guideMode.peek() === 'dock' && !from && !phone && !outs.peek().dock) { if (layout.peek().dock.p === 'rail') place('dock', 'dock'); if (paneSize.peek().dock < 330) setPaneSize('dock', 460); guideTab.value = true; guideFront.value = true; return; }
  // open already: it takes the keyboard again, so Esc closes it and not the dialog behind it
  if (guideFloat.peek() && guideHost.peek() === from) { const d = (from && outs.peek()[from]?.document) || document, r = d.querySelector<HTMLElement>('.guide-float .guide-root'); if (r && !r.contains(d.activeElement)) r.focus({ preventScroll: true }); }
  guideHost.value = from; guideFloat.value = true;
}
export function closeGuide() {
  if (outs.peek().guide) { closePart('guide'); return; }
  guideFloat.value = false; guideTab.value = false; guideFront.value = false;
}
export const toggleGuide = () => (guideShown.peek() ? closeGuide() : openGuide());
export function setGuidePlace(p: GuidePlace) {
  if (p === 'popout') { openPart('guide'); if (outs.peek().guide) { guideFloat.value = false; guideTab.value = false; guideFront.value = false; } return; }
  if (outs.peek().guide) closePart('guide');
  guideMode.value = p; guideFloat.value = false; guideTab.value = false; guideFront.value = false; guideHost.value = null;
  // the window reports itself closed a moment later
  setTimeout(() => openGuide(), 0);
}
