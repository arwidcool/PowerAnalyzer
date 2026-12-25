// Shell state: dialogs, menus, toasts, themes and view choices. Copied from BetterSPICE state/ui.ts (dialogs, toasts,
// themes), trimmed to what this app has. Saved choices live in localStorage "pa.view"; automated runs (?e2e) start
// from the defaults.
import { signal, computed, effect } from '@preact/signals';
import { noteNotice } from './notices';
import { smallFirstStart } from './firstStart';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
const VIEW_KEY = 'pa.view';
function savedView(): Record<string, unknown> {
  if (automated) return {};
  try { return JSON.parse(localStorage.getItem(VIEW_KEY) || '{}') || {}; } catch { return {}; }
}
const v0 = savedView();

/* ---------- dialogs and menus ---------- */
export type DialogId = 'palette' | 'about' | 'keys' | 'connect' | 'calibrate' | 'curcal' | 'export' | 'uisize' | 'crash' | 'report' | 'recreport' | 'reopen' | 'guide' | 'news' | 'agents' | 'firmware' | null;
export const dialog = signal<DialogId>(null);
export const openMenu = signal<string | null>(null);
export function openDialog(d: DialogId) { openMenu.value = null; dialog.value = d; }
export function closeDialog() { dialog.value = null; }

/* ---------- themes (BetterSPICE View > Theme) ---------- */
export type ThemeId = 'dark' | 'graphite' | 'slate' | 'gray' | 'light';
export const THEMES: { id: ThemeId; label: string; base: 'dark' | 'light' }[] = [
  { id: 'dark', label: 'Dark', base: 'dark' },
  { id: 'graphite', label: 'Graphite', base: 'dark' },
  { id: 'slate', label: 'Slate', base: 'dark' },
  { id: 'gray', label: 'Gray', base: 'light' },
  { id: 'light', label: 'Light', base: 'light' },
];
const isTheme = (t: unknown): t is ThemeId => THEMES.some(x => x.id === t);
const q = typeof location !== 'undefined' ? new URLSearchParams(location.search) : new URLSearchParams();
export const themeId = signal<ThemeId>(isTheme(q.get('theme')) ? q.get('theme') as ThemeId : isTheme(v0.themeId) ? v0.themeId : 'dark');
export const themeBase = computed(() => THEMES.find(x => x.id === themeId.value)?.base ?? 'dark');
export const pickTheme = (t: ThemeId) => { themeId.value = t; };
export function nextTheme() { const i = THEMES.findIndex(x => x.id === themeId.peek()); themeId.value = THEMES[(i + 1) % THEMES.length].id; }

/* ---------- readout layout (screens 22-24) and left pane tab (25-27) ---------- */
export type ReadoutLayout = 'A' | 'B' | 'C';
export const READOUTS: { id: ReadoutLayout; label: string }[] = [
  { id: 'A', label: 'Strip above the plot' }, { id: 'B', label: 'Instrument pane' }, { id: 'C', label: 'Instrument bar' },
];
const isRead = (x: unknown): x is ReadoutLayout => x === 'A' || x === 'B' || x === 'C';
export const readoutLayout = signal<ReadoutLayout>(isRead(q.get('read')) ? q.get('read') as ReadoutLayout : isRead(v0.readout) ? v0.readout : 'C');
export type LeftTab = 'Statistics' | 'Trigger and logic' | 'Events';
export const LEFT_TABS: LeftTab[] = ['Statistics', 'Trigger and logic', 'Events'];
export const leftTab = signal<LeftTab>(LEFT_TABS.includes(v0.leftTab as LeftTab) ? v0.leftTab as LeftTab : 'Statistics');

/** The Instrument pane folded to a 52 px rail (screen 43). */
export const libMini = signal<boolean>(typeof v0.libMini === 'boolean' ? v0.libMini : smallFirstStart);

/* ---------- interface size (View > Interface size) ---------- */
export const uiSize = signal<number>(typeof v0.uiSize === 'number' && v0.uiSize >= 0.75 && v0.uiSize <= 1.5 ? v0.uiSize : 1);

if (!automated) effect(() => {
  const v = JSON.stringify({ themeId: themeId.value, readout: readoutLayout.value, leftTab: leftTab.value, uiSize: uiSize.value, libMini: libMini.value });
  try { localStorage.setItem(VIEW_KEY, v); } catch { /* session only */ }
});
// Theme attributes on <html> before any canvas draws (BetterSPICE App.tsx line 88).
effect(() => {
  const h = document.documentElement;
  h.setAttribute('data-ground', themeBase.value);
  h.setAttribute('data-theme', themeId.value);
});

/** Centre note with a spinner while a long job runs (opening a recording). */
export const busyNote = signal<string | null>(null);

/* ---------- toasts (BetterSPICE showToast) ---------- */
export type ToastKind = 'info' | 'ok' | 'warn' | 'error';
export interface ToastAction { label: string; run: () => void }
export interface Toast { id: number; text: string; kind: ToastKind; at: number; action?: ToastAction }
export const toasts = signal<Toast[]>([]);
/** Every toast, newest last: the Activity tab lists them so a missed one can be read again. */
export const activity = signal<{ at: number; text: string; kind: ToastKind }[]>([]);

let toastSeq = 1;
const timers = new Map<number, { pause(): void; resume(): void; stop(): void }>();
function timer(id: number, ms: number) {
  let left = ms, start = Date.now(), h: ReturnType<typeof setTimeout> | null = setTimeout(() => dismissToast(id), ms);
  return {
    pause() { if (h) { clearTimeout(h); h = null; left -= Date.now() - start; } },
    resume() { if (!h) { start = Date.now(); h = setTimeout(() => dismissToast(id), Math.max(1200, left)); } },
    stop() { if (h) clearTimeout(h); h = null; timers.delete(id); },
  };
}
/** A toast for `ms` (longer for long text, up to 10 s). Kind is guessed from the words when not given. Up to 3 stack,
 *  the same text again restarts its time, hover holds it, click dismisses. */
export function showToast(text: string, ms = 2400, opts: { kind?: ToastKind; action?: ToastAction; detail?: string } = {}) {
  ms = Math.max(ms, Math.min(10000, 1000 + text.length * 45), opts.action ? 6000 : 0);
  const kind = opts.kind ?? (/\b(failed|cannot|could not|error|refused|not found|not saved|not started)\b/i.test(text) ? 'error' : 'info');
  const same = toasts.peek().find(x => x.text === text && x.kind === kind);
  if (same) {
    timers.get(same.id)?.stop(); timers.set(same.id, timer(same.id, ms));
    toasts.value = [...toasts.peek().filter(x => x !== same), { ...same, at: Date.now() }];
    return;
  }
  const t: Toast = { id: toastSeq++, text, kind, at: Date.now(), action: opts.action };
  const list = [...toasts.peek(), t];
  for (const old of list.slice(0, -3)) timers.get(old.id)?.stop();
  toasts.value = list.slice(-3);
  timers.set(t.id, timer(t.id, ms));
  const a = activity.peek();
  activity.value = [...(a.length >= 500 ? a.slice(-499) : a), { at: Date.now(), text, kind }];
  noteNotice(text, kind, opts.detail);                      // Notices panel keeps it too (state/notices.ts)
}
export function dismissToast(id: number) { timers.get(id)?.stop(); toasts.value = toasts.peek().filter(t => t.id !== id); }
export function holdToast(id: number, hold: boolean) { const t = timers.get(id); if (hold) t?.pause(); else t?.resume(); }
