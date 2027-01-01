// Recording edits: crop to a selection, downsample, rename, note (mockup screens 48 and 51). Each makes a new
// recording tab from the raw samples of an open one. Maths: cropmath.ts. Nothing here makes up a value: a crop holds
// the raw samples of its span, a downsample is the engine run again over the raw samples at the new rate (or, when
// the raw file is not there, the rows' own min, max and weighted means).
import { loadEngine } from '@/engine/wasm';
import { Avg } from '@/engine/types';
import { Capture, MAGIC, newCapture, captureFromRows, readHead, addTab, tabs, activeTab, type CapHeader } from './capture';
import { SPS } from './stream';
import { isoAt, tabWall } from './clock';
import { relMarks } from './marks';
import { cutOff, readOff } from './outlog';
import { cutOwn } from './ownspan.ts';
import { cutRelays } from './relays.ts';
import { FrameCutter, headLen, downRows, sliceRows, ROW_BYTES, type CropInfo } from './cropmath';
import { reviewSpan } from './selspan';
import { push } from './history';
import { powerAfter } from './poweron';
import { recKey } from './reckey';
import { labelNext } from './historyWatch';
import { showToast } from './ui';
import { startJob, Cancelled } from './job';
import type { Rows } from './pyramid';

export const RATES = [{ rate: 100000, label: '100 k', tag: '100k' }, { rate: 10000, label: '10 k', tag: '10k' }, { rate: 1000, label: '1 k', tag: '1k' }, { rate: 100, label: '100', tag: '100Hz' }];

const cutTo = (v: unknown, c: Capture, a: number, b: number) => { const l = readOff(v); return l ? cutOff(l, a - c.t0, b - c.t0) : undefined; };
const offOf = (c: Capture, a: number, b: number) => ({ outOff: cutTo(c.header?.outOff, c, a, b), own: cutOwn(c.own, a, b), relays: cutRelays(c.relays, a, b), powerOn: powerAfter(c.header?.powerOn, a - c.t0) });
const tabOf = (id: number) => tabs.value.find(t => t.id === id);
const uniq = (base: string) => { let n = base, k = 2; while (tabs.value.some(t => t.cap.name === n)) n = `${base}-${k++}`; return n; };
const headBytes = (h: CapHeader) => new TextEncoder().encode(MAGIC + JSON.stringify(h) + '\n');
/** Bytes of a crop held in memory. */
const CUT_HOLD = 64e6;
const tick = () => new Promise(r => setTimeout(r, 0));

/** Read a blob through a function in chunks, handing the thread back every 30 ms. */
async function each(b: Blob, f: (c: Uint8Array) => boolean | void) {
  const r = b.stream().getReader();
  let since = performance.now();
  for (;;) {
    const { done, value } = await r.read();
    if (done) break;
    if (f(value) === false) { await r.cancel(); break; }
    if (performance.now() - since > 30) { await tick(); since = performance.now(); }
  }
}

/** A capture read from a .pacap blob (head lines included). The blob stays as its raw source. */
export async function captureFromBlob(name: string, blob: Blob, say?: (share: number) => void, shift = 0): Promise<Capture> {
  const head = await readHead(blob);
  if (head.h.rows) { const c = await captureFromRows(name, head.h, [blob.slice(head.len)], say); c.rowFile = blob; c.note = head.h.note ?? ''; return c; }
  const cap = await newCapture(name, blob.size);
  cap.shift = shift;
  let fed = 0;
  await each(blob, c => { cap.push(c); say?.((fed += c.length) / blob.size); });
  cap.end();
  if (!cap.header) throw new Error('Not a PowerAnalyzer recording.');
  cap.source = blob;
  cap.note = cap.header.note ?? '';
  return cap;
}

/** The span a crop would take on a tab: the selection on it, else cursors A and B. Null when there is none. */
export function cropSpan(id: number): [number, number] | null {
  const t = tabOf(id); if (!t) return null;
  const s = reviewSpan(id);
  if (!s || !(s[1] > s[0])) return null;
  const a = Math.max(t.cap.t0, s[0]), b = Math.min(t.cap.t1, s[1]);
  return b > a ? [a, b] : null;
}

/** New recording from the raw samples of [t0, t1] of a tab. */
export async function cropTab(id: number, span = cropSpan(id)): Promise<void> {
  const tab = tabOf(id);
  if (!tab) return;
  if (!span) { showToast('Select a span first.', 3000); return; }
  const cap = tab.cap, [t0, t1] = span;
  const j = startJob(`Cropping ${cap.name}`);
  try {
    const name = uniq(`${cap.name}-crop`);
    const from = { name: cap.name, t0, t1 };
    let out: Capture;
    if (cap.source) {
      const T0 = Math.ceil((t0 - cap.shift) * SPS - 1e-6), T1 = Math.floor((t1 - cap.shift) * SPS + 1e-6);
      const first = new Uint8Array(await cap.source.slice(0, 65536).arrayBuffer());
      const hl = headLen(first);
      if (hl < 0) throw new Error('Recording header is damaged.');
      const cut = new FrameCutter(T0, T1);
      const rest = cap.source.slice(hl);
      let fed = 0, last = 0;
      // A long span does not fit in memory: what is cut goes into files of the browser's own.
      const kept: Blob[] = [], put = () => { if (cut.parts.length) kept.push(new Blob(cut.parts as Uint8Array<ArrayBuffer>[])); cut.parts = []; last = fed; };
      await each(rest, c => { cut.feed(c); j.at((fed += c.length) / rest.size / 2); if (fed - last >= CUT_HOLD) put(); return !cut.done; });
      put();
      const info: CropInfo = cut.info;
      if (info.multiRun) throw new Error('The recording holds several runs.');
      if (!info.samples) throw new Error('No raw samples in the span.');
      const at = info.first / SPS + cap.shift;
      const h: CapHeader = { ...(cap.header as CapHeader), from, note: cap.note || undefined, firstAt: isoAt(tabWall(tab, at)), marks: relMarks(id, at, t1), ...offOf(cap, at, t1) };
      delete h.part;
      out = await captureFromBlob(name, new Blob([headBytes(h) as Uint8Array<ArrayBuffer>, ...kept]), x => j.at(0.5 + x / 2));
      out.shift = 0;
    } else {
      out = await rowsCrop(cap, name, t0, t1, from, x => ({ firstAt: isoAt(tabWall(tab, x)), marks: relMarks(id, x, t1), ...offOf(cap, x, t1) }));
    }
    out.note = cap.note;
    labelNext(`Crop ${cap.name}`);
    addTab(out);
    showToast(`Cropped to ${name}.`, 2500, { kind: 'ok' });
  } catch (e) {
    if (e instanceof Cancelled) showToast('Crop cancelled.', 2500);
    else showToast(`Crop failed: ${(e as Error).message}`, 6000, { kind: 'error' });
  } finally { j.end(); }
}

/** A capture that holds rows only (no raw file to feed): copies of rows, with totals and counters set. */
export async function rowsCapture(name: string, header: CapHeader | null, rate: number, r: Rows, totals: ArrayLike<number>, counters: ArrayLike<number>, shift = 0): Promise<Capture> {
  const eng = await loadEngine();
  const cap = new Capture(name, new eng.Processor(10, Avg.Mean, 10, Avg.Off), rate);
  const g = (x: any) => { const y = new (x.constructor as any)(Math.max(1 << 16, r.n)); y.set(x.subarray(0, r.n)); return y; };
  cap.t = g(r.t); cap.a = g(r.a); cap.amin = g(r.amin); cap.amax = g(r.amax); cap.v = g(r.v); cap.vmin = g(r.vmin); cap.vmax = g(r.vmax);
  cap.p = g(r.p); cap.pmin = g(r.pmin); cap.pmax = g(r.pmax); cap.cnt = g(r.cnt); cap.gapN = g(r.gapN); cap.gaps = g(r.gaps); cap.range = g(r.range);
  cap.lostN = g(r.lostN); cap.skipN = g(r.skipN); cap.unmeasN = g(r.unmeasN); cap.fillA = g(r.fillA); cap.fillP = g(r.fillP);
  cap.n = r.n; cap.shift = shift;
  cap.totals.set(Array.from(totals).slice(0, 16)); cap.counters.set(Array.from(counters).slice(0, 10));
  if (header) cap.header = header;
  return cap;
}

async function rowsCrop(cap: Capture, name: string, t0: number, t1: number, from: NonNullable<CapHeader['from']>, start: (t: number) => Partial<CapHeader>): Promise<Capture> {
  const i0 = cap.find(t0), i1 = cap.find(t1 + 1e-12);
  if (i1 <= i0) throw new Error('No rows in the span.');
  const r = sliceRows(cap, i0, i1);
  const base = r.t[0];
  for (let i = 0; i < r.n; i++) r.t[i] -= base;
  const s = cap.cols(t0, t1, 1).stats;
  const tot = new Float64Array(16);
  tot.set([s.a[0], s.a[1], s.a[2], NaN, s.v[0], s.q, s.e, s.gaps, s.p[0], s.n, s.p[1], s.p[2], s.v[1], s.v[2]]);
  const cnt = new Float64Array(10); cnt[4] = s.lost; cnt[7] = 2 * s.n; cnt[8] = s.skipped; cnt[9] = s.unmeasured;
  const out = await rowsCapture(name, { ...(cap.header as CapHeader), from, ...start(base) }, cap.rate, r, tot, cnt, 0);
  out.corrected = !cap.uncorrected;
  return out;
}

/** Why a rate cannot be made from this tab, or null. */
export function whyNotRate(cap: Capture, rate: number): string | null {
  if (cap.source) return rate > SPS ? 'Above the record rate.' : null;
  if (cap.rate < rate) return 'Rows are coarser.';
  if (Math.round(SPS / rate) % Math.round(SPS / cap.rate) !== 0) return 'Not a whole step.';
  return null;
}
export const rowsAt = (cap: Capture, rate: number) => Math.ceil((cap.t1 - cap.t0) * rate) + 1;

/** New recording at `rate` samples per second: mean, min and max of every step. */
export async function downsampleTab(id: number, rate: number): Promise<void> {
  const tab = tabOf(id);
  if (!tab) return;
  const cap = tab.cap, why = whyNotRate(cap, rate);
  if (why) { showToast(`Downsample failed: ${why}`, 5000, { kind: 'error' }); return; }
  const j = startJob(`Downsampling ${cap.name}`);
  try {
    const tag = RATES.find(x => x.rate === rate)?.tag ?? String(rate);
    const name = uniq(`${cap.name}-${tag}`);
    const from = { name: cap.name, t0: cap.t0, t1: cap.t1, rate };
    let out: Capture;
    if (cap.source) {
      const eng = await loadEngine();
      out = new Capture(name, new eng.Processor(rate, Avg.Mean, 10, Avg.Off), rate);
      const first = new Uint8Array(await cap.source.slice(0, 65536).arrayBuffer());
      const hl = headLen(first);
      if (hl < 0) throw new Error('Recording header is damaged.');
      out.start({ ...(cap.header as CapHeader), from, note: cap.note || undefined, firstAt: isoAt(tabWall(tab, cap.t0)), marks: relMarks(id, cap.t0), own: cutOwn(cap.own, cap.t0, cap.t1), relays: cutRelays(cap.relays, cap.t0, cap.t1) });
      const rest = cap.source.slice(hl);
      let fed = 0;
      await each(rest, c => { out.push(c); j.at((fed += c.length) / rest.size); });
      out.end();
      out.shift = cap.shift;
    } else {
      const r = downRows(cap, 0, cap.n, rate);
      out = await rowsCapture(name, { ...(cap.header as CapHeader), from, firstAt: isoAt(tabWall(tab, cap.t0)), marks: relMarks(id, cap.t0), own: cutOwn(cap.own, cap.t0, cap.t1), relays: cutRelays(cap.relays, cap.t0, cap.t1) }, rate, r, cap.totals, cap.counters, cap.shift);
      out.corrected = !cap.uncorrected;
    }
    out.note = cap.note;
    labelNext(`Downsample ${cap.name}`);
    addTab(out);
    showToast(`Saved as ${name}.`, 2500, { kind: 'ok' });
  } catch (e) {
    if (e instanceof Cancelled) showToast('Downsample cancelled.', 2500);
    else showToast(`Downsample failed: ${(e as Error).message}`, 6000, { kind: 'error' });
  } finally { j.end(); }
}

/** New size of a downsample in bytes: one row per step, as kept in memory and in a project. */
export const newSize = (cap: Capture, rate: number) => rowsAt(cap, rate) * ROW_BYTES;

export function renameTab(id: number, name: string) {
  const t = tabOf(id), n = name.trim();
  if (!t || !n || n === t.cap.name) return;
  const old = t.cap.name;
  const set = (v: string) => { t.cap.name = v; tabs.value = [...tabs.value]; };
  set(n);
  push({ label: `Rename "${old}"`, undo: () => set(old), redo: () => set(n) });
}

const NOTES = 'pa.notes';
/** Notes typed before 12-22 were kept under the name too: still read, never written. */
const oldKey = (c: Capture) => `${c.header?.started ?? ''}|${c.header?.unit ?? ''}|${c.name}`;
/** Notes typed for recordings, kept by what made them so a renamed or reopened file finds its note again. */
export function restoreNote(c: Capture) {
  if (c.note) return;
  try { const m = JSON.parse(localStorage.getItem(NOTES) || '{}') as Record<string, string>; c.note = m[recKey(c.header)] ?? m[oldKey(c)] ?? ''; } catch { /* none */ }
}
export function setNote(id: number, text: string) {
  const t = tabOf(id); if (!t || t.cap.note === text) return;
  const old = t.cap.note;
  const set = (x: string) => {
    const c = tabOf(id)?.cap ?? t.cap; c.note = x; // read again since, as for Load only: the one that is open
    try {
      const m = JSON.parse(localStorage.getItem(NOTES) || '{}') as Record<string, string>;
      delete m[oldKey(c)];
      if (x) m[recKey(c.header)] = x; else delete m[recKey(c.header)];
      localStorage.setItem(NOTES, JSON.stringify(m));
    } catch { /* session only */ }
  };
  set(text);
  push({ label: `Note on "${t.cap.name}"`, merge: 'note' + id, undo: () => set(old), redo: () => set(text) });
}
