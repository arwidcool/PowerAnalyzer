// Command registry: one source for menus, toolbar, palette and keys. Copied from BetterSPICE shell/commands.ts,
// without the editor scope. The user's own keys (KeyEditor.tsx) are kept in "pa.keys", only where they differ.
import { signal } from '@preact/signals';
import { showToast } from '@/state/ui';
import { isDesktop } from '@/link/desktop';
import { keyFor, KEPT, readOverrides, refused, type Overrides } from './keymap';

export interface Command {
  id: string;
  label: string;
  /** Display form: "Ctrl+S", "F5", "Shift+E". Alternates with " / ". */
  hotkey?: string;
  defaultHotkey?: string;
  run: () => void;
  /** "File/Save": first part the menu, a middle part a fly-out, the last part ignored. */
  menuPath?: string;
  /** Separators are drawn where the group number changes. */
  group?: number;
  /** Group heading drawn above the first row of this group. */
  heading?: string;
  enabled?: () => boolean;
  /** Toast when a key or the palette runs it while disabled. */
  disabledHint?: string;
  /** Hover text of the greyed menu row. */
  disabledTitle?: () => string;
  checked?: () => boolean;
  /** Runs while a dialog or menu is open. */
  priority?: boolean;
  /** Runs from a text field without taking focus out of it. */
  keepFocus?: boolean;
  /** Single keys (no Ctrl, no F-key) that must still work while typing: none by default. */
  typing?: boolean;
  /** Not listed in the palette. */
  hidden?: boolean;
  /** Highlighted row (the mockup's orange bar, Output off). */
  hl?: () => boolean;
}

const registry = new Map<string, Command>();
export const commandsVersion = signal(0);

const KEYS = 'pa.keys', automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
export const userKeys = signal<Overrides>(automated ? {} : readOverrides(localStorage.getItem(KEYS), isDesktop()));
export function setKeys(o: Overrides) {
  userKeys.value = o;
  for (const c of registry.values()) c.hotkey = keyFor(c, o);
  commandsVersion.value++;
  if (automated) return;
  try { localStorage.setItem(KEYS, JSON.stringify(o)); } catch (e) { showToast(`Keys not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
}

export function registerAll(cmds: Command[]) {
  for (const c of cmds) { c.defaultHotkey ??= c.hotkey ?? ''; c.hotkey = keyFor(c, userKeys.peek()); registry.set(c.id, c); }
  commandsVersion.value++;
}
export function getCommand(id: string) { return registry.get(id); }
export function allCommands(): Command[] { return [...registry.values()]; }

export const keysOf = (h: string | undefined): string[] => (h ?? '').split(' / ').map(s => s.trim()).filter(Boolean);
/** The key a menu shows: the first one that gets here. A browser keeps some for itself. */
export const keyShown = (h: string | undefined): string | undefined => keysOf(h).find(k => isDesktop() || refused(k, false) !== KEPT);
export function hotkeyOf(id: string): string { commandsVersion.value; return keysOf(registry.get(id)?.hotkey)[0] ?? ''; }
export const hotkeyParen = (id: string) => { const k = hotkeyOf(id); return k ? ` (${k})` : ''; };
/** Tooltip of a toolbar button: the label, its key, or why it is greyed. */
export function titleOf(id: string): string {
  const c = registry.get(id); if (!c) return '';
  if (c.enabled && !c.enabled()) return c.disabledTitle?.() || c.label;
  return c.label + hotkeyParen(id);
}

export function runCommand(id: string): boolean {
  const c = registry.get(id);
  if (!c) return false;
  if (c.enabled && !c.enabled()) { showToast(c.disabledHint || c.disabledTitle?.() || 'Not available now.', 3500); return false; }
  c.run();
  return true;
}

export function menuCommands(menu: string): Command[] {
  return allCommands().filter(c => c.menuPath && c.menuPath.split('/')[0] === menu)
    .map((c, i) => ({ c, i })).sort((a, b) => (a.c.group ?? 0) - (b.c.group ?? 0) || a.i - b.i).map(x => x.c);
}

/* ---------- keys ---------- */

export function eventToHotkey(e: KeyboardEvent): string {
  if (['Control', 'Shift', 'Alt', 'Meta', 'AltGraph'].includes(e.key)) return '';
  const altGr = !!e.getModifierState?.('AltGraph');
  const parts: string[] = [];
  if ((e.ctrlKey || e.metaKey) && !altGr) parts.push('Ctrl');
  if (e.altKey && !altGr) parts.push('Alt');
  // letters and digits by their key position, so Shift and keyboard layouts do not change them
  let k = /^Key[A-Z]$/.test(e.code) ? e.code.slice(3) : /^Digit\d$/.test(e.code) ? e.code.slice(5) : e.key;
  if (k === ' ') k = 'Space'; else if (k === 'Escape') k = 'Esc'; else if (k === 'Delete') k = 'Del';
  else if (k.length === 1) k = k.toUpperCase(); else k = k.replace(/^Arrow/, '');
  if (e.shiftKey && (k.length > 1 || /[A-Z0-9]/.test(k))) parts.push('Shift');
  parts.push(k);
  return parts.join('+');
}
export function normalise(h: string): string {
  const p = h.split('+').map(s => s.trim()); const key = p.pop()!;
  return [...['Ctrl', 'Alt', 'Shift'].filter(m => p.includes(m)), key.length === 1 ? key.toUpperCase() : key.replace(/^Arrow/, '')].join('+');
}
export function findCommand(hk: string): Command | undefined {
  const n = normalise(hk);
  for (const c of registry.values()) for (const k of keysOf(c.hotkey)) if (normalise(k) === n) return c;
  return undefined;
}

/** By its tag, not its class: a field in a detached window is not an HTMLElement of this one. */
export const isField = (t: EventTarget | null) => { const e = t as Partial<HTMLInputElement> | null; return !!e?.tagName && (!!e.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(e.tagName))
  && !(e.tagName === 'INPUT' && /^(checkbox|radio|button|range)$/.test(e.type ?? '')); };
/** Lists, menus and sliders that take the arrow keys themselves. */
const ARROWS = '[role="menu"], [role="menubar"], [role="listbox"], [role="radiogroup"], [role="slider"], [role="separator"], [role="dialog"], [role="spinbutton"], .guide-root';
const arrowTaken = (t: EventTarget | null) => !!(t as HTMLElement | null)?.closest?.(ARROWS);
/** Browser reload keys: the WebView would reload the page when nothing takes them. */
const RELOAD = new Set(['F5', 'Ctrl+R', 'Ctrl+Shift+R', 'Ctrl+F5']);

/** Global key handler. While a dialog or menu is open (`isBlocked`) only priority commands and Ctrl+K run. While a
 *  text field has focus only Ctrl keys, F-keys and Esc reach commands. */
export function installHotkeys(isBlocked: () => boolean): () => void {
  // Space presses a button only when Tab reached it. After a click it is the plot's key: it must not press Output again.
  let tabbed = false;
  const down = () => { tabbed = false; };
  const handle = (e: KeyboardEvent) => {
    const hk = eventToHotkey(e); if (!hk) return;
    if (hk === 'Tab' || hk === 'Shift+Tab') tabbed = true;
    if (hk === 'Space' && (e.defaultPrevented || e.repeat || (tabbed && e.target instanceof HTMLElement && e.target.closest('button, a, input, [role="button"], [tabindex]')))) return;
    if (/(^|\+)(Left|Right|Up|Down)$/.test(hk) && (e.defaultPrevented || arrowTaken(e.target))) return;
    const typing = isField(e.target);
    if (typing && !hk.startsWith('Ctrl') && !/^F\d+$/.test(hk) && hk !== 'Esc') return;
    const c = findCommand(hk);
    if (!c) { if (RELOAD.has(hk)) e.preventDefault(); return; }
    // Esc in a field: the field gets it first (cancels the edit); a dialog closes on the next Esc
    if (typing && hk === 'Esc' && e.defaultPrevented) return;
    if (isBlocked() && !c.priority) { if (RELOAD.has(hk)) e.preventDefault(); return; }
    // A key that cannot act says why, the same words as the greyed menu row.
    if (c.enabled && !c.enabled()) { e.preventDefault(); const why = c.disabledHint || c.disabledTitle?.(); if (why) showToast(why, 3500); return; }
    e.preventDefault();
    if (typing && !c.keepFocus && hk !== 'Esc') (e.target as HTMLElement).blur();
    c.run();
  };
  window.addEventListener('keydown', handle); window.addEventListener('pointerdown', down, true);
  return () => { window.removeEventListener('keydown', handle); window.removeEventListener('pointerdown', down, true); };
}

/* ---------- fuzzy search (palette) ---------- */
export function fuzzyScore(query: string, text: string): number {
  const q = query.toLowerCase().replace(/\s+/g, ''), t = text.toLowerCase();
  if (!q) return 0;
  const direct = t.indexOf(query.toLowerCase().trim());
  if (direct >= 0) return 1000 - direct * 2 - t.length * 0.1;
  let score = 0, ti = 0, prev = -2;
  for (let qi = 0; qi < q.length; qi++) {
    let found = -1;
    while (ti < t.length) { if (t[ti] === q[qi]) { found = ti; break; } ti++; }
    if (found < 0) return -1;
    const sow = found === 0 || /[\s/._-]/.test(t[found - 1]);
    score += 10 + (found === prev + 1 ? 15 : 0) + (sow ? 20 : 0);
    prev = found; ti++;
  }
  return score - t.length * 0.1;
}
