// Pulses, charge budget and checks of the part on screen (screens 59 to 61): the live view or a recording's view. It
// is counted from the rows (min and max of every raw block) and the engine's raw statistics, again when the view moves,
// and twice a second while the live view follows.
import { signal, effect } from '@preact/signals';
import { tabs, activeTab, type Capture } from './capture';
import { SPS, liveRows, BASE_RATE } from './stream';
import { statsFor, viewOf } from './sel';
import { searchPulses, foundOf, groupNames, rename, type Found, type Grouped, type Named, type PulseRows, meanOf } from './pulses';
import { buffersOf } from './pulsebuf';
import PulseWorker from './pulses.worker.ts?worker&inline';
import type { PulseGot, PulseJob, PulseOut } from './pulses.worker';
import { readChecks, evaluate, type Check, type Measured } from './checkmath';
import type { SpanStats } from './selmath';
import { covered } from './pyramid';
import { useEffect } from 'preact/hooks';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function load<T>(key: string, d: T): T {
  if (automated || typeof localStorage === 'undefined') return d;
  try { const v = JSON.parse(localStorage.getItem(key) || 'null'); return v ?? d; } catch { return d; }
}
export const LEVEL_DEF = 100e-6;
const p0 = load<{ level?: number; auto?: boolean; names?: Named[] }>('pa.pulses', {});
/** The level follows the signal. Off once one is typed. */
export const levelAuto = signal(p0.auto ?? !(p0.level! > 0 && p0.level !== LEVEL_DEF));
/** The level in use. */
export const level = signal(typeof p0.level === 'number' && p0.level > 0 ? p0.level : LEVEL_DEF);
export const names = signal<Named[]>(Array.isArray(p0.names) ? p0.names : []);
export const checks = signal<Check[]>(readChecks(load<unknown>('pa.checks', [])));
effect(() => {
  const p = JSON.stringify({ level: levelAuto.value ? LEVEL_DEF : level.value, auto: levelAuto.value, names: names.value }), c = JSON.stringify(checks.value);
  if (automated) return;
  try { localStorage.setItem('pa.pulses', p); localStorage.setItem('pa.checks', c); } catch { /* session only */ }
});
/** A project's settings applied at once. */
export function applyAnalysis(s: Record<string, string>) {
  try {
    const p = JSON.parse(s['pa.pulses'] ?? '{}') || {}, c = JSON.parse(s['pa.checks'] ?? '[]');
    if (p.level > 0) level.value = p.level;
    levelAuto.value = p.auto ?? !(p.level > 0 && p.level !== LEVEL_DEF);
    if (Array.isArray(p.names)) names.value = p.names;
    checks.value = readChecks(c);
  } catch { /* keep */ }
}

/** The Pulses tab has been opened: the marks and the charge budget stay on. */
export const pulsesUsed = signal(false);
export const pickedGroup = signal(0);

export interface Analysis {
  tab: number; t0: number; t1: number;
  /** Why pulses cannot be found here, else null. */
  why: string | null;
  /** The level used. */
  level: number;
  rows: PulseRows; found: Found; grouped: Grouped; stats: SpanStats | null; rowDur: number;
  /** First row under a level of the voltage, for Go to fail. */
  vmin: ArrayLike<number>;
}
export const analysis = signal<Analysis | null>(null);

const EMPTY: PulseRows = { n: 0, t: [], amax: [], a: [], cnt: [], gap: [] };

/** The level the signal gave last, kept while it still fits. */
let gave: number | null = null;

/** The live rows last read: a held view keeps them after the live buffer has moved past it. */
let snap: { t0: number; t1: number; rows: NonNullable<ReturnType<typeof liveRows>> } | null = null;

export function compute(tab: number, t0: number, t1: number): Analysis {
  let rows: PulseRows = EMPTY, vmin: ArrayLike<number> = [], why: string | null = null, rowDur = 0, i0 = 0, i1 = 0;
  if (tab === 0) {
    let r = liveRows(t0, t1);
    rowDur = 1 / BASE_RATE;
    if (r) snap = { t0, t1, rows: r };
    else if (snap && snap.t0 === t0 && snap.t1 === t1) r = snap.rows;
    if (r) { rows = r; vmin = r.vmin; i1 = r.n; } else why = t1 - t0 > 25 ? 'Shorten the window.' : 'Too old for pulses. Follow the live view.';
  } else {
    const c = tabs.peek().find(x => x.id === tab)?.cap;
    if (c && c.n) {
      i0 = c.find(t0); i1 = c.find(t1 + 1e-9);
      rows = { n: c.n, t: c.t, amax: c.amax, a: c.a, cnt: c.cnt, gap: c.gapN, lost: c.lostN, cov: i => covered(c, i), fill: c.fillA, v: c.v, range: c.range }; vmin = c.vmin; rowDur = 1 / c.rate;
    }
  }
  const s = searchPulses(rows, i0, i1, { level: levelAuto.peek() ? null : level.peek(), gave, rowDur, sps: SPS });
  gave = s.gave;
  return { tab, t0, t1, why, level: s.level ?? level.peek(), rows, found: s.found, grouped: s.grouped, stats: statsFor(tab, t0, t1), rowDur, vmin };
}

/** The live view's search runs in a worker, one at a time. 'none': no worker here, count it now. */
let worker: Worker | null = null, off = false, ask = 0, open: { id: number; done: (o: PulseGot) => void } | null = null;
export function searchLater(t0: number, t1: number, use: (a: Analysis) => void): 'sent' | 'busy' | 'none' {
  if (off || typeof Worker === 'undefined') return 'none';
  if (open) return 'busy';
  const r = liveRows(t0, t1); if (!r) return 'none';
  const rowDur = 1 / BASE_RATE, auto = levelAuto.peek(), lv = level.peek(), stats = statsFor(0, t0, t1), { cov: _, vmin, vmax, cover, ...rows } = r;
  try {
    if (!worker) {
      worker = new PulseWorker();
      worker.onmessage = (e: MessageEvent<PulseOut>) => { const o = open, x = e.data; open = null; if ('error' in x) off = true; else if (o && o.id === x.id) o.done(x); };
      worker.onerror = () => { off = true; open = null; };
    }
    worker.postMessage({ id: ++ask, o: { level: auto ? null : lv, gave, rowDur, sps: SPS }, rows, cover } satisfies PulseJob, buffersOf(rows, cover)); // handed over and back: a copy of 85,000 rows held the page up
  } catch { off = true; return 'none'; }
  open = { id: ask, done: o => {
    if (activeTab.peek() !== 0 || auto !== levelAuto.peek() || (!auto && lv !== level.peek())) return; // asked for something else since
    const cover = o.cover as Uint16Array, r = { ...o.rows, vmin, vmax, cover, cov: (j: number) => cover[j] } as NonNullable<ReturnType<typeof liveRows>>;
    gave = o.gave; snap = { t0, t1, rows: r };
    use({ tab: 0, t0, t1, why: null, level: o.level ?? lv, rows: r, found: foundOf(o.pulses, o.sums), grouped: o.grouped, stats, rowDur, vmin });
  } };
  return 'sent';
}
const later = (t0: number, t1: number) => searchLater(t0, t1, a => { if (levelAuto.peek()) level.value = a.level; analysis.value = a; checked.value = a; });

/** What the checks judge: the whole of a recording, the part on screen of the live view. */
export const checked = signal<Analysis | null>(null);

let lastKey = '', lastWhole = '', lastCap: Capture | null = null;
/** Count again when what is shown changed. `force` skips the check. */
export function refreshAnalysis(force = false) {
  const tab = activeTab.peek(), v = viewOf(tab);
  if (tab < 0 || !v || !(v[1] > v[0])) { analysis.value = null; checked.value = null; lastKey = lastWhole = ''; lastCap = null; return; }
  const c = tab ? tabs.peek().find(x => x.id === tab)?.cap ?? null : null;
  if (c !== lastCap) { lastCap = c; lastKey = lastWhole = ''; } // read again, as for Load only: the same rows with other currents
  const lv = levelAuto.peek() ? 'auto' : level.peek(), key = `${tab}|${v[0]}|${v[1]}|${lv}|${c ? c.n : 0}`;
  if (!force && !tab && key !== lastKey) { const s = later(v[0], v[1]); if (s === 'sent') lastKey = key; if (s !== 'none') return; }
  if (force || key !== lastKey) { lastKey = key; const a = compute(tab, v[0], v[1]); if (levelAuto.peek()) level.value = a.level; analysis.value = a; }
  if (!c) { checked.value = analysis.peek(); lastWhole = ''; return; }
  const all = `${tab}|${c.n}|${lv}`;
  if (checks.peek().length && (force || all !== lastWhole)) { lastWhole = all; checked.value = compute(tab, c.t0, c.t1); }
  else if (!checks.peek().length) { checked.value = null; lastWhole = ''; }
}
/** Counted only while something shows it: the Pulses or Checks tab, the budget, or a check. */
export const wanted = signal(false);
if (typeof window !== 'undefined') setInterval(() => { if (wanted.peek() || pulsesUsed.peek() || checks.peek().length) refreshAnalysis(); }, 400);

export const namesOf = (a: Analysis) => groupNames(a.grouped.groups, names.value);
export function renameGroup(a: Analysis, i: number, name: string) { const g = a.grouped.groups[i]; if (g) names.value = rename(names.peek(), g, name); }

/** What the checks compare against. */
export function measured(a: Analysis | null): Measured {
  const s = a?.stats;
  if (!a || !s || !(s.n > 0)) return { data: false, lost: s?.lost ?? 0, none: s ? s.gaps - s.lost : 0, peak: NaN, mean: NaN, vmin: NaN, charge: NaN, sleep: NaN, pulses: [] };
  const nm = namesOf(a), r = a.grouped.rest;
  return {
    data: true, lost: s.lost, none: s.gaps - s.lost, peak: s.a[2], mean: s.a[0], vmin: s.v[1], charge: s.q,
    sleep: !a.why ? meanOf(r.q, r.t) : NaN,
    pulses: a.grouped.groups.map((g, i) => ({ name: nm[i], q: g.qMax })),
  };
}
export const outcomes = (a: Analysis | null) => { const m = measured(a); return checks.value.map(c => ({ c, o: evaluate(c, m) })); };

export function addCheck(c: Omit<Check, 'id'>) { checks.value = [...checks.peek(), { ...c, id: checks.peek().reduce((n, x) => Math.max(n, x.id), 0) + 1 }]; }
export function editCheck(c: Check) { checks.value = checks.peek().map(x => (x.id === c.id ? c : x)); }
export function removeCheck(id: number) { checks.value = checks.peek().filter(x => x.id !== id); }

/** Where a failed check first fails, as a time. Null when it has no one place (mean, sleep, total charge). */
export function failTime(c: Check, a: Analysis): number | null {
  if (c.kind === 'pulse') {
    const i = namesOf(a).indexOf(c.pulse ?? '');
    return a.found.pulses.find(p => p.group === i && p.q > c.limit)?.t0 ?? null;
  }
  if (c.kind !== 'peak' && c.kind !== 'vmin') return null;
  const tab = a.tab ? tabs.peek().find(x => x.id === a.tab) : null;
  const i0 = tab ? tab.cap.find(a.t0) : 0, i1 = tab ? tab.cap.find(a.t1 + 1e-9) : a.rows.n;
  for (let i = i0; i < i1; i++) {
    if (!(a.rows.cnt[i] > 0)) continue;
    if (c.kind === 'peak' ? a.rows.amax[i] > c.limit : a.vmin[i] < c.limit) return a.rows.t[i];
  }
  return null;
}

/** Counts the shown part again while a figure from it is on screen, without the pulse marks on the plot. */
export function useAnalysis() {
  useEffect(() => { refreshAnalysis(true); const t = setInterval(() => refreshAnalysis(), 500); return () => clearInterval(t); }, []);
}
