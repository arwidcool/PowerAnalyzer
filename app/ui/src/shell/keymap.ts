// The user's own keys (screen 77). Pure: which keys are free to use, who has a key, what changes when one is taken.
export interface Keyed { id: string; label: string; hotkey?: string; defaultHotkey?: string }
/** The user's keys by command, only where they differ from the app's own. '' is no key. */
export type Overrides = Record<string, string>;

const split = (h: string | undefined) => (h ?? '').split(' / ').map(s => s.trim()).filter(Boolean);
/** One spelling per key: Ctrl, Alt, Shift, then the key. "Ctrl++" is the plus key. */
export function norm(h: string): string {
  const plus = h.endsWith('++'), p = (plus ? h.slice(0, -2) : h).split('+').map(s => s.trim()), key = plus ? '+' : p.pop()!;
  return [...['Ctrl', 'Alt', 'Shift'].filter(m => p.includes(m)), key.length === 1 ? key.toUpperCase() : key.replace(/^Arrow/, '')].join('+');
}

const WINDOWS = new Set(['Alt+F4', 'Alt+Tab', 'Alt+Shift+Tab', 'Alt+Esc', 'Alt+Space', 'Ctrl+Esc', 'Ctrl+Shift+Esc', 'Ctrl+Alt+Del', 'PrintScreen']);
/** Chrome and Edge act on these before a page can. */
const BROWSER = new Set(['Ctrl+W', 'Ctrl+Shift+W', 'Ctrl+F4', 'Ctrl+T', 'Ctrl+Shift+T', 'Ctrl+N', 'Ctrl+Shift+N', 'Ctrl+Tab', 'Ctrl+Shift+Tab', 'Ctrl+PageUp', 'Ctrl+PageDown']);
const APP = new Set(['Esc', 'Enter', 'Tab', 'Shift+Tab']);
const TEXT = new Set(['Ctrl+C', 'Ctrl+V', 'Ctrl+X', 'Ctrl+A']);

export const KEPT = 'The browser keeps this key.';
/** Why this key cannot be used, or null. */
export function refused(key: string, desktop: boolean): string | null {
  const k = norm(key), last = k.split('+').pop();
  if (last === 'Dead' || last === 'Unidentified' || last === 'Process') return 'This key cannot be read.';
  if (WINDOWS.has(k)) return 'Windows keeps this key.';
  if (!desktop && BROWSER.has(k)) return KEPT;
  if (k === 'F1') return 'The guide uses this key.';
  if (APP.has(k)) return 'Dialogs and menus use this key.';
  if (TEXT.has(k)) return 'Copy and paste use this key.';
  return null;
}
/** Other commands that have this key now. */
export const clashes = <C extends Keyed>(cmds: C[], id: string, key: string): C[] => { const n = split(key).map(norm); return cmds.filter(c => c.id !== id && split(c.hotkey).some(k => n.includes(norm(k)))); };

/** Give `id` this key ('' for none). Every other command that had it loses it, and only it. */
export function assign(cmds: Keyed[], o: Overrides, id: string, key: string): Overrides {
  const next = { ...o }, mine = split(key).map(norm);
  const set = (c: Keyed, h: string) => { if (h === (c.defaultHotkey ?? '')) delete next[c.id]; else next[c.id] = h; };
  for (const c of clashes(cmds, id, key)) set(c, split(c.hotkey).filter(k => !mine.includes(norm(k))).join(' / '));
  const me = cmds.find(c => c.id === id);
  if (me) set(me, key);
  return next;
}
/** The key a command has with the user's changes. */
export const keyFor = (c: Keyed, o: Overrides) => (Object.hasOwn(o, c.id) ? o[c.id] : c.defaultHotkey ?? '');

/** Stored keys as read back: only texts, and none the app must refuse. */
export function readOverrides(json: string | null, desktop: boolean): Overrides {
  let v: unknown;
  try { v = JSON.parse(json || '{}'); } catch { return {}; }
  const out: Overrides = {};
  if (v && typeof v === 'object' && !Array.isArray(v)) for (const [id, k] of Object.entries(v)) if (typeof k === 'string' && k.length < 60 && split(k).every(x => !refused(x, desktop))) out[id] = k;
  return out;
}
/** Words found in the label or the key. */
export const matches = (q: string, label: string, key: string) => { const t = `${label} ${key}`.toLowerCase(); return q.toLowerCase().split(/\s+/).filter(Boolean).every(w => t.includes(w)); };
