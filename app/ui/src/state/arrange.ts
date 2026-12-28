// The arrangeable layout as data: which section sits in which pane, the bottom tabs in one or two panels, the named
// layouts, and reading it all back from storage. No signals and no page here (tests/arrange.test.mjs).

export const SECTION_IDS = ['instrument', 'device', 'relays', 'range', 'port', 'stats', 'selections', 'readings', 'totals', 'battlife', 'prot', 'pulses'] as const;
export type SecId = typeof SECTION_IDS[number];
export const SECTION_NAME: Record<SecId, string> = {
  instrument: 'Instrument', device: 'Device', relays: 'Relays', range: 'Auto-range', port: 'Logic pins', stats: 'Statistics',
  selections: 'Selections', readings: 'Readings', totals: 'Totals', battlife: 'Battery life', prot: 'Protection', pulses: 'Pulse cards',
};
export const TAB_IDS = ['Pulses', 'Marks', 'Checks', 'Logic', 'Trigger', 'Captures', 'Histogram', 'Math', 'Measure', 'Spectrum', 'Hardware', 'Log', 'Console', 'Faults', 'Activity'] as const;

export type Readouts = 'A' | 'B' | 'C';
export type Column = 'left' | 'right' | 'off';
export interface Arr {
  left: SecId[]; right: SecId[]; off: SecId[];
  /** One or two bottom panels of tab ids. A section in the bottom is "sec:<id>". */
  groups: string[][];
  hidden: string[];
  /** Width of the left bottom panel against the right one. */
  share: number;
}
/** A move's target: a pane, the hidden list, a bottom panel, or "split" to make the second panel. */
export type Zone = Column | 'g0' | 'g1' | 'split';

const LEFT: SecId[] = ['relays', 'range', 'prot', 'instrument', 'device', 'stats', 'port'];
const RIGHT: SecId[] = ['pulses', 'battlife', 'totals', 'readings', 'selections'];

export const isSec = (x: unknown): x is SecId => (SECTION_IDS as readonly unknown[]).includes(x);
const isTab = (x: unknown): x is string => (TAB_IDS as readonly unknown[]).includes(x);
/** "sec:totals" and "totals" both name the section. */
export const secOf = (id: string): SecId | null => { const s = id.startsWith('sec:') ? id.slice(4) : id; return isSec(s) ? s : null; };
export const tabName = (t: string) => { const s = secOf(t); return s ? SECTION_NAME[s] : t; };

/** The app's own layout (mockup 10, 12-27). */
export function defaultArr(_readouts: Readouts): Arr {
  const left = [...LEFT], right = [...RIGHT];
  return { left, right, off: [], groups: [[...TAB_IDS]], hidden: [], share: 1 };
}
/** Where a section sits by default. */
export function homeOf(id: SecId, readouts: Readouts): 'left' | 'right' { return defaultArr(readouts).left.includes(id) ? 'left' : 'right'; }
/** Readings is a pane section in readouts A only: B has its own pane for it, C the bar. */
export const available = (id: SecId, readouts: Readouts) => id !== 'readings' || readouts === 'A';

/** Anything read from storage or a file made sound: known ids only, each once, nothing lost, one or two panels. */
export function normalize(raw: unknown, readouts: Readouts): Arr | null {
  if (!raw || typeof raw !== 'object') return null;
  const r = raw as Record<string, unknown>;
  const list = (v: unknown) => (Array.isArray(v) ? v : []);
  if (!Array.isArray(r.left) && !Array.isArray(r.right) && !Array.isArray(r.groups)) return null;
  const seenSec = new Set<SecId>(), seenTab = new Set<string>();
  const secs = (v: unknown) => list(v).filter((x): x is SecId => isSec(x) && !seenSec.has(x) && !!seenSec.add(x));
  const tabs = (v: unknown) => list(v).filter((x): x is string => {
    if (typeof x !== 'string' || seenTab.has(x)) return false;
    const s = x.startsWith('sec:') ? secOf(x) : null;
    if (s) { if (seenSec.has(s)) return false; seenSec.add(s); } else if (!isTab(x)) return false;
    seenTab.add(x); return true;
  });
  const left = secs(r.left), right = secs(r.right), off = secs(r.off);
  const groups = list(r.groups).map(tabs);
  const hidden = tabs(r.hidden).filter(isTab);
  const kept = [groups[0] ?? [], groups.slice(1).flat()].filter(g => g.length);
  const a: Arr = { left, right, off, groups: kept.length ? kept : [[]], hidden, share: typeof r.share === 'number' && r.share >= 0.5 && r.share <= 2 ? r.share : 1 };
  // What is new since it was saved comes in at its home.
  const def = defaultArr(readouts);
  for (const c of ['left', 'right'] as const) def[c].forEach((id, i) => { if (!seenSec.has(id)) a[c].splice(Math.min(i, a[c].length), 0, id); });
  // A new tab goes behind its neighbour, or last when that is not in sight.
  TAB_IDS.forEach((t, i) => {
    if (seenTab.has(t)) return;
    const g = i ? groupOf(a, TAB_IDS[i - 1]) : -1, l = a.groups[Math.max(0, g)];
    l.splice(g < 0 ? l.length : l.indexOf(TAB_IDS[i - 1]) + 1, 0, t);
  });
  return a;
}

const clone = (a: Arr): Arr => ({ left: [...a.left], right: [...a.right], off: [...a.off], groups: a.groups.map(g => [...g]), hidden: [...a.hidden], share: a.share });
export const columnOf = (a: Arr, id: SecId): Column | 'bottom' => (a.left.includes(id) ? 'left' : a.right.includes(id) ? 'right' : a.off.includes(id) ? 'off' : 'bottom');
export const groupOf = (a: Arr, tab: string) => a.groups.findIndex(g => g.includes(tab));

/** Move a section or a tab into a zone, before the item `before`, at the end when null. The same arrangement comes
 *  back when the move makes no sense. A panel tab goes to the bottom or is hidden; a section goes anywhere. */
export function move(a: Arr, id: string, zone: Zone, before: string | null): Arr {
  const sec = secOf(id), tab = sec ? `sec:${sec}` : id;
  if (!sec && !isTab(id)) return a;
  if (before === id || before === tab) return a;
  if (!sec && (zone === 'left' || zone === 'right')) return a;
  if (zone === 'split' && (a.groups.length > 1 || !a.groups[0].some(t => t !== tab))) return a;
  if (zone === 'g1' && a.groups.length < 2) zone = 'split';
  const b = clone(a);
  b.left = b.left.filter(x => x !== sec); b.right = b.right.filter(x => x !== sec); b.off = b.off.filter(x => x !== sec);
  b.hidden = b.hidden.filter(x => x !== tab); b.groups = b.groups.map(g => g.filter(x => x !== tab));
  const put = (l: string[], x: string) => { const i = before ? l.indexOf(before) : -1; l.splice(i < 0 ? l.length : i, 0, x); };
  if (zone === 'left' || zone === 'right') put(b[zone], sec!);
  else if (zone === 'off') { if (sec) put(b.off, sec); else put(b.hidden, tab); }
  else if (zone === 'split') b.groups.push([tab]);
  else put(b.groups[zone === 'g0' ? 0 : Math.min(1, b.groups.length - 1)], tab);
  b.groups = b.groups.filter(g => g.length);
  if (!b.groups.length) b.groups = [[]];
  return b;
}
export const hide = (a: Arr, id: string) => move(a, id, 'off', null);
/** One place up (-1) or down (1) in its list: a pane, or a bottom panel. */
export function step(a: Arr, id: string, dir: -1 | 1, avail: (s: SecId) => boolean = () => true): Arr {
  const sec = secOf(id), tab = sec ? `sec:${sec}` : id;
  const b = clone(a);
  const lists: string[][] = [b.left, b.right, ...b.groups];
  for (const l of lists) {
    const i = l.indexOf(l === b.left || l === b.right ? sec ?? id : tab);
    if (i < 0) continue;
    let j = i + dir;
    while (j >= 0 && j < l.length && (l === b.left || l === b.right) && !avail(l[j] as SecId)) j += dir;
    if (j < 0 || j >= l.length) return a;
    [l[i], l[j]] = [l[j], l[i]];
    return b;
  }
  return a;
}
/** Two panels into one, or one into two: `keep` stays on the left. */
export function split(a: Arr, keep: string): Arr {
  if (a.groups.length > 1) { const b = clone(a); b.groups = [b.groups.flat()]; return b; }
  const other = a.groups[0].find(t => t !== keep);
  return other ? move(a, other, 'split', null) : a;
}
/** The tab each panel shows: the wanted one when it is there, else the first. */
export const activeOf = (a: Arr, want: readonly string[]): string[] => a.groups.map((g, i) => (g.includes(want[i]) ? want[i] : want.find(t => g.includes(t)) ?? g[0] ?? ''));

/* ---------- named layouts ---------- */
export interface Snapshot {
  arr: Arr | null; act: string[];
  panes: { lib: 'dock' | 'rail'; side: 'dock' | 'rail'; dock: 'dock' | 'rail' };
  mini: boolean; dockH: number; tracks: [boolean, boolean, boolean]; logI: boolean; win: number; range: boolean;
}
function built(p: { left: SecId[]; right: SecId[]; groups: string[][]; panes: Snapshot['panes'] } & Partial<Snapshot> & { share?: number }): Snapshot {
  const used = [...p.left, ...p.right], flat = p.groups.flat();
  const arr: Arr = { left: p.left, right: p.right, off: SECTION_IDS.filter(s => !used.includes(s)), groups: p.groups, hidden: TAB_IDS.filter(t => !flat.includes(t)), share: p.share ?? 1 };
  return { arr, act: p.groups.map(g => g[0]), panes: p.panes, mini: p.mini ?? false, dockH: p.dockH ?? 236, tracks: p.tracks ?? [true, true, true], logI: p.logI ?? false, win: p.win ?? 2, range: p.range ?? true };
}
const all = { lib: 'dock', side: 'dock', dock: 'dock' } as const;
export const BUILTIN: Record<string, Snapshot> = {
  'Start': built({ left: ['instrument', 'relays', 'stats'], right: ['selections', 'readings', 'totals', 'prot'],
    groups: [['Log', 'Pulses', 'Trigger', 'Captures', 'Math', 'Faults']], panes: { lib: 'rail', side: 'rail', dock: 'rail' } }),
  'Bench': built({ left: ['instrument', 'relays', 'range', 'stats'], right: ['readings', 'prot', 'totals'],
    groups: [['Log', 'Faults', 'Activity'], ['Math', 'Measure']], panes: all }),
  'Sleep current': built({ left: ['instrument', 'range'], right: ['readings', 'pulses', 'selections', 'battlife', 'totals'],
    groups: [['Pulses', 'Checks'], ['Histogram', 'Spectrum']], panes: all, mini: true, tracks: [true, false, false], logI: true, win: 20, dockH: 300, share: 1.4 }),
  'Battery': built({ left: ['instrument', 'device', 'relays'], right: ['readings', 'battlife', 'totals', 'prot'],
    groups: [['Log', 'Captures', 'Activity']], panes: all, tracks: [true, true, false], win: 600, dockH: 190 }),
  'Logic': built({ left: ['instrument', 'port', 'stats'], right: ['readings', 'selections', 'totals'],
    groups: [['Logic'], ['Trigger']], panes: { lib: 'rail', side: 'rail', dock: 'dock' }, tracks: [true, false, false], range: false, dockH: 420 }),
};

/** What is kept under "pa.arrange". `name` '' is the user's own layout; `mine` holds it while a named one is shown. */
export interface Kept { v: 1; arr: Arr | null; name: string; mine: Snapshot | null; saved: Record<string, Snapshot> }
export const emptyKept = (): Kept => ({ v: 1, arr: null, name: '', mine: null, saved: {} });
export const NAME_MAX = 24;
/** A name a layout of one's own may have: not empty, not a built-in one. Null when not. */
export function cleanName(s: string): string | null {
  const n = s.replace(/\s+/g, ' ').trim().slice(0, NAME_MAX);
  const low = n.toLowerCase();
  return !n || low === 'default' || low === '__proto__' || Object.keys(BUILTIN).some(k => k.toLowerCase() === low) ? null : n;
}
function snapshot(raw: unknown, readouts: Readouts): Snapshot | null {
  if (!raw || typeof raw !== 'object') return null;
  const r = raw as Record<string, unknown>;
  const p = (r.panes ?? {}) as Record<string, unknown>, place = (v: unknown) => (v === 'rail' ? 'rail' as const : 'dock' as const);
  const t = Array.isArray(r.tracks) ? r.tracks.map(Boolean) : [true, true, true];
  const tracks: Snapshot['tracks'] = [t[0] ?? true, t[1] ?? true, t[2] ?? true];
  const num = (v: unknown, d: number, lo: number, hi: number) => (typeof v === 'number' && v >= lo && v <= hi ? v : d);
  return {
    arr: normalize(r.arr, readouts), act: Array.isArray(r.act) ? r.act.filter((x): x is string => typeof x === 'string').slice(0, 2) : [],
    panes: { lib: place(p.lib), side: place(p.side), dock: place(p.dock) }, mini: r.mini === true, dockH: num(r.dockH, 236, 90, 4000),
    tracks: tracks.some(Boolean) ? tracks : [true, true, true], logI: r.logI === true, win: num(r.win, 2, 1e-4, 1e6), range: r.range !== false,
  };
}
/** The stored text, broken or not, as sound data. */
export function readKept(text: string | null | undefined, readouts: Readouts): Kept {
  const k = emptyKept();
  let r: Record<string, unknown>;
  try { r = JSON.parse(text ?? '') as Record<string, unknown>; } catch { return k; }
  if (!r || typeof r !== 'object' || r.v !== 1) return k;
  k.arr = normalize(r.arr, readouts);
  k.mine = snapshot(r.mine, readouts);
  if (r.saved && typeof r.saved === 'object') for (const [n, v] of Object.entries(r.saved as object)) {
    const name = cleanName(n), s = snapshot(v, readouts);
    if (name && s) k.saved[name] = s;
  }
  if (typeof r.name === 'string' && (Object.hasOwn(BUILTIN, r.name) || Object.hasOwn(k.saved, r.name))) k.name = r.name;
  return k;
}
/** A project's layouts over these: its view wins, own layouts of both are kept. */
export function mergeKept(here: Kept, project: Kept): Kept {
  return { ...project, mine: project.mine ?? here.mine, saved: { ...here.saved, ...project.saved } };
}
export function rename(k: Kept, from: string, to: string): Kept {
  const n = cleanName(to);
  if (!n || !Object.hasOwn(k.saved, from) || (n !== from && Object.hasOwn(k.saved, n))) return k;
  const saved = Object.fromEntries(Object.entries(k.saved).map(([key, v]) => [key === from ? n : key, v]));
  return { ...k, saved, name: k.name === from ? n : k.name };
}
export function remove(k: Kept, name: string): Kept {
  if (!Object.hasOwn(k.saved, name)) return k;
  const saved = { ...k.saved }; delete saved[name];
  return { ...k, saved, name: k.name === name ? '' : k.name };
}
/** The text of the stored tab choice. */
export function readActive(text: string | null | undefined): string[] {
  try { const a = JSON.parse(text ?? '[]'); return Array.isArray(a) ? a.filter((x): x is string => typeof x === 'string' && (isTab(x) || (/^sec:/.test(String(x)) && !!secOf(String(x))))).slice(0, 2) : []; }
  catch { return []; }
}
