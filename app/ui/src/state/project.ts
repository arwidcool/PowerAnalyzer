// Projects (mockup screen 50): one .paproj file holds every open recording (raw data), the selections, names, notes,
// overlay and the app settings kept in localStorage under "pa.".
//
// File: line "PAPROJ1", one JSON line (the manifest), then the data. Each recording is a byte range of the data:
//   raw   the recording's .pacap file as it is (every raw sample), read back through the engine on open;
//   rows  recordings with no raw file (a trigger capture, a downsample): the rows as typed arrays, see ROW_PARTS.
// The file is a Blob made of the sources' own blobs, so nothing large is copied in memory and the browser streams it.
import { signal } from '@preact/signals';
import { tabs, activeTab, addTab, type Capture, type Tab } from './capture';
import { sels, mainSel, saveMain, activeSel } from './sel';
import { refs, refList, addRef } from './refs';
import { applyYScale } from './yscale';
import { batch, batchAsync } from './history';
import { labelNext } from './historyWatch';
import { captureFromBlob, rowsCapture, restoreNote } from './recedit';
import { countKinds, emptyRows, meanFill, ROW_BYTES } from './cropmath';
import { cloudHint } from './cloudhint';
import { busyNote, showToast, themeId, readoutLayout, leftTab, uiSize, libMini, THEMES, type ThemeId } from './ui';
import { selMode, selCols, unitsAh, batt, monOpen, monPin, monItems, monPos } from './sel';
import { recMode, recLength, setRecRate } from './record';
import { REC_RATES } from './rowfile';
import { saveBytes, isDesktop } from '@/link/desktop';
import { applyAnalysis } from './analysis';
import { applyLab } from './labset';
import { applyLogic } from './logic';
import type { Rows } from './pyramid';
import { relMarks, setTabMarks } from './marks';
import { setClock } from './clock';
import { setSnap } from './snap';
import { applyArrange } from './arrangeStore';
import { applySide } from './sideStore';

const MAGIC = 'PAPROJ1\n';
export const EXT = '.paproj';
/** The project's own settings are every localStorage key under "pa." except these (device list, palette history, notes, recents), and the device limits and View only: those are the user's. */
const SKIP = new Set(['pa.limits', 'pa.connect.view', 'pa.units', 'pa.connect.auto', 'pa.palRecent', 'pa.notes', 'pa.marks', 'pa.sels', 'pa.recentProj', 'pa.recs', 'pa.keys', 'pa.news', 'pa.agentPort', 'pa.checkActs']);
const KEYS_LIVE = new Set(['pa.view', 'pa.otii', 'pa.recMode', 'pa.recLength', 'pa.recRate', 'pa.pulses', 'pa.checks', 'pa.yscale', 'pa.math', 'pa.measure', 'pa.spectrum', 'pa.logic', 'pa.clock', 'pa.snap', 'pa.arrange', 'pa.docktab', 'pa.sidetabs']);

export const projName = signal('');
let projHandle: FileSystemFileHandle | null = null;

export interface Recent { name: string; at: number }
const RKEY = 'pa.recentProj';
export const recents = signal<Recent[]>((() => { try { const a = JSON.parse(localStorage.getItem(RKEY) || '[]'); return Array.isArray(a) ? a.slice(0, 8) : []; } catch { return []; } })());

/* ---------- file handles of recent projects, kept in IndexedDB ---------- */
function idb(): Promise<IDBDatabase> {
  return new Promise((res, rej) => { const q = indexedDB.open('pa-proj', 1); q.onupgradeneeded = () => q.result.createObjectStore('h'); q.onsuccess = () => res(q.result); q.onerror = () => rej(q.error); });
}
async function putHandle(name: string, h: FileSystemFileHandle | null) {
  if (!h) return;
  try { const d = await idb(); d.transaction('h', 'readwrite').objectStore('h').put(h, name); } catch { /* no handle store */ }
}
async function getHandle(name: string): Promise<FileSystemFileHandle | null> {
  try { const d = await idb(); return await new Promise(r => { const q = d.transaction('h').objectStore('h').get(name); q.onsuccess = () => r((q.result as FileSystemFileHandle) ?? null); q.onerror = () => r(null); }); } catch { return null; }
}
function remember(name: string) {
  recents.value = [{ name, at: Date.now() }, ...recents.value.filter(r => r.name !== name)].slice(0, 8);
  try { localStorage.setItem(RKEY, JSON.stringify(recents.value)); } catch { /* session only */ }
}

/* ---------- what a project holds ---------- */
const ROW_PARTS = [['t', 8], ['a', 8], ['p', 8], ['pmin', 8], ['pmax', 8], ['cnt', 8], ['v', 8], ['gapN', 8], ['amin', 4], ['amax', 4], ['vmin', 4], ['vmax', 4], ['gaps', 1], ['range', 1]] as const;
const FOUR = new Set<string>(ROW_PARTS.filter(([, n]) => n === 4).map(([k]) => k));
const CTORS: Record<number, any> = { 8: Float64Array, 4: Float32Array };
/** Behind them since 12-23: the samples without a value by kind, then what short pauses count for charge and energy. */
const COUNT_PARTS = ['lostN', 'skipN', 'unmeasN'] as const, FILL_PARTS = ['fillA', 'fillP'] as const;

const recBytes = (c: Capture) => (c.source ?? c.rowFile)?.size ?? c.n * (ROW_BYTES - 4 * FOUR.size);
export function holds() {
  const n = tabs.value.length, s = sels.value.filter(x => tabs.value.some(t => t.id === x.tab)).length;
  const parts = [`${n} recording${n === 1 ? '' : 's'}`, `${s} selection${s === 1 ? '' : 's'}`];
  const nr = refList.value.filter(r => r.tab !== 0).length;
  if (nr) parts.push(`${nr} reference${nr === 1 ? '' : 's'}`);
  parts.push('settings');
  return { text: parts.join(', '), bytes: tabs.value.reduce((a, t) => a + recBytes(t.cap), 0) + 4096 };
}
export const fmtBytes = (b: number) => (b >= 1e9 ? `${(b / 1e9).toFixed(2)} GB` : b >= 1e6 ? `${(b / 1e6).toFixed(1)} MB` : `${Math.max(1, Math.round(b / 1e3))} kB`);

function settings(): Record<string, string> {
  const o: Record<string, string> = {};
  for (let i = 0; i < localStorage.length; i++) {
    const k = localStorage.key(i)!;
    if (k.startsWith('pa.') && !SKIP.has(k)) o[k] = localStorage.getItem(k)!;
  }
  return o;
}

/** The project as one blob. */
export function buildProject(name: string): Blob {
  const data: BlobPart[] = [];
  let off = 0;
  const add = (b: Blob) => { data.push(b); const o = off; off += b.size; return { off: o, len: b.size }; };
  const list = tabs.value;
  const recs = list.map(t => {
    const c = t.cap;
    const base = { name: c.name, note: c.note, header: c.header, view: t.view, mark: t.mark, marks: relMarks(t.id, c.t0), rate: c.rate, shift: c.shift, active: activeTab.value === t.id };
    const file = c.source ?? c.rowFile;
    if (file) return { ...base, kind: 'raw' as const, ...add(file) };
    const parts: BlobPart[] = [...ROW_PARTS.map(([k]) => k), ...COUNT_PARTS, ...FILL_PARTS].map(k => { const x = (c as any)[k].subarray(0, c.n); return FOUR.has(k) ? Float32Array.from(x) : x; });
    return { ...base, kind: 'rows' as const, n: c.n, corrected: !c.uncorrected, totals: Array.from(c.totals), counters: Array.from(c.counters), ...add(new Blob(parts)) };
  });
  const idx = (tab: number) => list.findIndex(t => t.id === tab);
  const manifest = {
    v: 1, app: 'PowerAnalyzer', version: __PA_VERSION__, name, saved: new Date().toISOString(), recordings: recs,
    selections: sels.value.filter(s => idx(s.tab) >= 0).map(s => ({ name: s.name, color: s.color, rec: idx(s.tab), t0: s.t0, t1: s.t1, o: s.o })),
    refs: refList.value.filter(r => idx(r.tab) >= 0).map(r => ({ rec: idx(r.tab), off: r.off, c: r.c, on: r.on })),
    settings: settings(),
  };
  return new Blob([MAGIC + JSON.stringify(manifest) + '\n', ...data], { type: 'application/octet-stream' });
}

/* ---------- save ---------- */
const showSavePicker = () => (window as unknown as { showSaveFilePicker?: (o: unknown) => Promise<FileSystemFileHandle> }).showSaveFilePicker;
export const showDirPicker = () => (window as unknown as { showDirectoryPicker?: (o?: unknown) => Promise<FileSystemDirectoryHandle> }).showDirectoryPicker;
const clean = (n: string) => n.trim().replace(/[\\/:*?"<>|]+/g, '-').replace(/\.paproj$/i, '') || 'project';

async function write(h: FileSystemFileHandle, b: Blob) { const w = await h.createWritable(); await w.write(b); await w.close(); }

/** Save to a folder handle, the browser's save dialog, the desktop dialog or a download. Returns the file name, null when cancelled. */
export async function saveProjectAs(rawName: string, dir: FileSystemDirectoryHandle | null): Promise<string | null> {
  const name = clean(rawName), file = name + EXT;
  busyNote.value = 'Saving project';
  try {
    const blob = buildProject(name);
    let h: FileSystemFileHandle | null = null;
    if (dir) { h = await dir.getFileHandle(file, { create: true }); await write(h, blob); }
    else if (showSavePicker()) {
      try { h = await showSavePicker()!({ suggestedName: file, types: [{ description: 'PowerAnalyzer project', accept: { 'application/octet-stream': [EXT] } }] }); } catch (e) { if ((e as Error).name === 'AbortError') return null; throw e; }
      await write(h, blob);
    } else if (isDesktop()) {
      const n = await saveBytes(new Uint8Array(await blob.arrayBuffer()), file, { name: 'PowerAnalyzer project', ext: 'paproj' });
      if (!n) return null;
    } else {
      const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = file; a.click();
      setTimeout(() => URL.revokeObjectURL(a.href), 30_000);
    }
    projName.value = name; projHandle = h;
    remember(name); void putHandle(name, h);
    showToast(`Project saved: ${file}.`, 3000, { kind: 'ok' });
    return file;
  } catch (e) {
    showToast(`Project not saved: ${(e as Error).message}`, 6000, { kind: 'error' });
    return null;
  } finally { busyNote.value = null; }
}

/** The project's save dialog (screen 50) is open. */
export const saveDlg = signal(false);
/** Save project: straight to the same file when it has one, else the dialog. */
export async function saveProject(asNew = false) {
  if (!asNew && projHandle) {
    busyNote.value = 'Saving project';
    try { await write(projHandle, buildProject(projName.value)); remember(projName.value); showToast(`Project saved: ${projHandle.name}.`, 3000, { kind: 'ok' }); }
    catch (e) { showToast(`Project not saved: ${(e as Error).message}`, 6000, { kind: 'error' }); }
    finally { busyNote.value = null; }
    return;
  }
  saveDlg.value = true;
}

/* ---------- open ---------- */
export function newProject() {
  batch('New project', () => { tabs.value = []; activeTab.value = 0; sels.value = []; mainSel.value = null; activeSel.value = null; refs.value = []; });
  projName.value = ''; projHandle = null;
}

function applyLive(s: Record<string, string>) {
  applyAnalysis(s);
  applyArrange(s); if (s['pa.sidetabs']) applySide(s['pa.sidetabs']);
  applyYScale(s);
  applyLab(s); applyLogic(s);
  const j = (k: string) => { try { return JSON.parse(s[k] ?? '{}') || {}; } catch { return {}; } };
  const v = j('pa.view');
  if (THEMES.some(t => t.id === v.themeId)) themeId.value = v.themeId as ThemeId;
  if (v.readout === 'A' || v.readout === 'B' || v.readout === 'C') readoutLayout.value = v.readout;
  if (typeof v.leftTab === 'string') leftTab.value = v.leftTab;
  if (typeof v.uiSize === 'number' && v.uiSize >= 0.75 && v.uiSize <= 1.5) uiSize.value = v.uiSize;
  if (typeof v.libMini === 'boolean') libMini.value = v.libMini;
  const o = j('pa.otii');
  if (o.selMode === 'sel' || o.selMode === 'rec') selMode.value = o.selMode;
  if (Array.isArray(o.selCols)) selCols.value = o.selCols;
  if (typeof o.unitsAh === 'boolean') unitsAh.value = o.unitsAh;
  if (o.batt) batt.value = { ...batt.value, ...o.batt };
  if (typeof o.monOpen === 'boolean') monOpen.value = o.monOpen;
  if (typeof o.monPin === 'boolean') monPin.value = o.monPin;
  if (Array.isArray(o.monItems)) monItems.value = o.monItems;
  if ('monPos' in o) monPos.value = o.monPos ?? null;
  if (s['pa.clock']) setClock(s['pa.clock'] === '1');
  if (s['pa.snap']) setSnap(s['pa.snap'] === '1');
  if (s['pa.recMode'] === 'timed' || s['pa.recMode'] === 'manual') recMode.value = s['pa.recMode'];
  const rl = parseFloat(s['pa.recLength'] ?? ''); if (rl > 0) recLength.value = rl;
  const rr = REC_RATES.find(r => String(r) === s['pa.recRate']); if (rr !== undefined) setRecRate(rr);
}

export async function openProjectFile(f: Blob & { name?: string }, handle: FileSystemFileHandle | null = null): Promise<boolean> {
  busyNote.value = `Opening ${f.name ?? 'project'}`;
  try {
    let head = new Uint8Array(await f.slice(0, 1 << 22).arrayBuffer());
    if (new TextDecoder().decode(head.subarray(0, MAGIC.length)) !== MAGIC) throw new Error('Not a PowerAnalyzer project.');
    let k = head.indexOf(10, MAGIC.length);
    while (k < 0 && head.length < Math.min(f.size, 1 << 28)) { const from = head.length; head = new Uint8Array(await f.slice(0, from * 2).arrayBuffer()); k = head.indexOf(10, from); }
    if (k < 0) throw new Error('Project header is damaged.');
    const m = JSON.parse(new TextDecoder().decode(head.subarray(MAGIC.length, k)));
    if (m.v !== 1 || !Array.isArray(m.recordings)) throw new Error('Project version not known.');
    const base = k + 1;
    const caps: Capture[] = [];
    for (const r of m.recordings) {
      const blob = f.slice(base + r.off, base + r.off + r.len);
      let c: Capture;
      if (r.kind === 'raw') { c = await captureFromBlob(r.name, blob, undefined, r.shift ?? 0); } // before its samples: their times have it in them
      else {
        const buf = await blob.arrayBuffer(), rows: Rows = emptyRows(r.n); rows.n = r.n;
        let o = 0;
        for (const [key, sz] of ROW_PARTS) {
          const bytes = sz * r.n;
          (rows as any)[key] = sz === 1 ? (key === 'range' ? new Int8Array(buf, o, r.n) : new Uint8Array(buf, o, r.n)) : new CTORS[sz](buf.slice(o, o + bytes));
          o += bytes;
        }
        if (r.len >= o + 12 * r.n) for (const key of COUNT_PARTS) { rows[key] = new Uint32Array(buf.slice(o, o + 4 * r.n)); o += 4 * r.n; }
        else countKinds(rows);
        if (r.len >= o + 16 * r.n) for (const key of FILL_PARTS) { rows[key] = new Float64Array(buf.slice(o, o + 8 * r.n)); o += 8 * r.n; }
        else meanFill(rows);
        c = await rowsCapture(r.name, r.header, r.rate, rows, r.totals.map((x: number | null) => x ?? NaN), r.counters, r.shift ?? 0); // JSON has no NaN
        if (typeof r.corrected === 'boolean') c.corrected = r.corrected;
      }
      c.name = r.name; c.shift = r.shift ?? c.shift; c.note = r.note ?? c.note;
      caps.push(c);
    }
    await batchAsync(`Open project ${m.name ?? ''}`.trim(), async () => {
      tabs.value = []; sels.value = []; mainSel.value = null; activeSel.value = null; refs.value = [];
      const ids: number[] = [];
      let act = 0;
      caps.forEach((c, i) => {
        const r = m.recordings[i];
        labelNext(`Open ${c.name}`);
        ids.push(addTab(c, r.view, r.mark ?? null));
        if (r.marks) setTabMarks(ids[i], r.marks);
        if (r.active) act = ids[i];
      });
      for (const s of m.selections ?? []) {
        const tab = ids[s.rec]; if (tab === undefined) continue;
        mainSel.value = { tab, t0: s.t0, t1: s.t1, o: s.o ?? s.t0 };
        const n = saveMain();
        if (n) sels.value = sels.value.map(x => (x.id === n.id ? { ...x, name: s.name, color: s.color } : x));
      }
      // Projects saved before 12-22 hold one overlay.
      for (const r of m.refs ?? (m.overlay ? [m.overlay] : [])) if (ids[r.rec] !== undefined) addRef(ids[r.rec], r.off, r.c, r.on !== false);
      activeSel.value = null;
      activeTab.value = act || (ids.length ? ids[ids.length - 1] : 0);
    });
    const st = (m.settings ?? {}) as Record<string, string>;
    let later = false;
    for (const [key, v] of Object.entries(st)) {
      if (!key.startsWith('pa.') || SKIP.has(key)) continue;
      if (localStorage.getItem(key) !== v && !KEYS_LIVE.has(key)) later = true;
      try { localStorage.setItem(key, v); } catch { /* session only */ }
    }
    applyLive(st);
    for (const c of caps) restoreNote(c);
    projName.value = m.name || (f.name ?? '').replace(/\.paproj$/i, ''); projHandle = handle;
    remember(projName.value); void putHandle(projName.value, handle);
    showToast(later ? `Project opened. Some settings apply at next start.` : 'Project opened.', 4000, { kind: 'ok' });
    return true;
  } catch (e) {
    showToast(`Project not opened: ${(e as Error).message}`, 6000, { kind: 'error' });
    return false;
  } finally { busyNote.value = null; }
}

/** File > Open project: the browser's file dialog (a picked handle is kept for Open recent). */
export async function pickProject() {
  const open = (window as unknown as { showOpenFilePicker?: (o: unknown) => Promise<FileSystemFileHandle[]> }).showOpenFilePicker;
  if (open) {
    try {
      const [h] = await open({ types: [{ description: 'PowerAnalyzer project', accept: { 'application/octet-stream': [EXT] } }] });
      await openProjectFile(await h.getFile(), h);
    } catch (e) { if ((e as Error).name !== 'AbortError') showToast(`Project not opened: ${(e as Error).message}`, 6000, { kind: 'error' }); }
    return;
  }
  document.getElementById('pa-open-proj')?.click();
}
export async function openRecent(name: string) {
  const h = await getHandle(name);
  if (h) {
    try {
      const q = (h as any).queryPermission ? await (h as any).queryPermission({ mode: 'read' }) : 'granted';
      if (q !== 'granted' && (await (h as any).requestPermission({ mode: 'read' })) !== 'granted') throw new Error('Access refused.');
      await openProjectFile(await h.getFile(), h); return;
    } catch (e) { showToast(`${name}: ${(e as Error).message}`, 4000, { kind: 'error' }); }
  }
  showToast(`Pick ${name}${EXT}.`, 3500);
  void pickProject();
}

export { cloudHint };
export type { Tab };
