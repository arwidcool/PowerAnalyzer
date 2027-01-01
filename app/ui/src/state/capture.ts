// Captures: the raw PAS1 bytes of a recording, read back through the same engine as the live view. Every raw sample
// goes through the engine (owner: raw samples first); the rows kept for the plot are min/max/mean blocks of them, so
// a spike is never lost. Totals (charge, energy, mean) come from the engine over every raw sample.
//
// File format .pacap: the line "PACAP1", one JSON line (the header), then the raw stream bytes exactly as they came.
import { addOwn, readOwn, type Own } from './ownspan.ts';
import { addRelays, readRelays, type Relays } from './relays.ts';
import { signal } from '@preact/signals';
import { loadEngine } from '@/engine/wasm';
import { breather } from '@/engine/hist';
import { Avg, ROW, type Processor } from '@/engine/types';
import { AGG, type Place } from '@/engine/lab/protocol';
import { SPS } from './stream';
import { alone } from '@/engine/alone';
import type { HeadExtra } from './rechead';
import { LOST_MAX, Pyramid, type ColsOut } from './pyramid';
import { joinRow } from './foldrows';

export const MAGIC = 'PACAP1\n';
import { ROWS_MAGIC, ROW_FILE, RowReader, type RowsHead } from './rowfile';
export interface CapHeader extends HeadExtra { app: 'PowerAnalyzer'; version: string; unit: string; started: string; setV: number | null; limitA: number | null;
  /** A recording saved in parts: this part's number, from 1. */
  part?: number;
  /** Files a recording saved in parts was joined from. */
  parts?: number;
  /** Note typed in Recording info. */
  note?: string;
  /** PC time of the first sample. Files from before 12-23 do not have it (state/clocktext.ts). */
  firstAt?: string;
  /** When a part of the live stream was kept, for telling two with the same first sample apart. */
  made?: string;
  /** Marks, seconds from the first sample (state/marks.ts). */
  marks?: { t: number; text: string }[];
  /** Times the output was off, seconds from the first sample (state/outlog.ts). Not there: not known. */
  outOff?: [number, number][];
  /** Times with the output relay open, seconds from the first sample (state/ownspan.ts). */
  own?: [number, number][];
  /** Recorded from power-on: when the output came on, seconds from the first sample (state/poweron.ts). */
  powerOn?: number;
  /** state/relays.ts, times from the start. */
  relays?: Relays;
  /** The file holds means, min and max of blocks, no raw samples (state/rowfile.ts). */
  rows?: RowsHead;
  /** Made by Crop or Downsample from another recording (state/recedit.ts). */
  from?: { name: string; t0: number; t1: number; rate?: number } }

/** Plot rows kept per capture at most; the block size is chosen from the file size so it fits. */
export const MAX_ROWS = 2_000_000;
const PLACE_STEP = 1 << 20;
/** Stream bytes per second of raw samples (PAS1 at 400 kSPS per channel), to size the blocks before decoding. */
const BYTES_PER_S = 2_430_000;

export class Capture {
  name: string; header: CapHeader | null = null;
  t = new Float64Array(1 << 16); a = new Float64Array(1 << 16); amin: Float32Array | Float64Array = new Float64Array(1 << 16); amax: Float32Array | Float64Array = new Float64Array(1 << 16);
  /** Exact mean of v*i per row, its extremes, and the valid samples behind the row (the weight of its means). */
  p = new Float64Array(1 << 16); pmin = new Float64Array(1 << 16); pmax = new Float64Array(1 << 16); cnt = new Float64Array(1 << 16);
  v = new Float64Array(1 << 16); vmin: Float32Array | Float64Array = new Float64Array(1 << 16); vmax: Float32Array | Float64Array = new Float64Array(1 << 16);
  gapN = new Float64Array(1 << 16); lostN = new Uint32Array(1 << 16); skipN = new Uint32Array(1 << 16); unmeasN = new Uint32Array(1 << 16); fillA = new Float64Array(1 << 16); fillP = new Float64Array(1 << 16); gaps = new Uint8Array(1 << 16); range = new Int8Array(1 << 16); n = 0;
  bytes = 0; rate: number;
  /** Note of Recording info, saved in the header of recordings made from this one and in projects. */
  note = '';
  /** Of rows made from another recording: no engine has read them. Null: the engine or the header tells. */
  corrected: boolean | null = null;
  /** True until the unit's calibration record is loaded (Recording info). */
  get uncorrected() { return this.corrected !== null ? !this.corrected : this.means && !this.out ? this.means.corrected === false : this.proc.uncorrected(); }
  /** The file it was opened from: File > Export writes it again unchanged as raw .pacap. */
  source: Blob | null = null;
  /** The same for a recording of means: it has no raw samples, so nothing reads it as a source of them. */
  rowFile: Blob | null = null;
  /** Recorded as means, min and max: the blocks it is made of. */
  get means(): RowsHead | null { return this.header?.rows ?? null; }
  /** A recording of means while it runs: its rows go here and are not kept, so days need no memory. */
  out: { take(rows: Float64Array, k: number): void; n: number; t0: number; t1: number } | null = null;
  /** Times with the output relay open: from the samples, or as the header tells where there are none. */
  private ownL: Own = [];
  get own(): Own { return this.ownL.length || !this.header?.own ? this.ownL : (this.ownL = readOwn(this.header.own).map(([a, b]) => [a + this.t0, b + this.t0])); }
  private relayL: Relays = [];
  get relays(): Relays { return this.relayL.length || !this.header?.relays ? this.relayL : (this.relayL = readRelays(this.header.relays).map(r => [r[0] + this.t0, r[1], r[2]])); }
  /** Faults seen while it was recorded, null for a file opened later: the file does not hold them. */
  faults: number | null = null;
  totals = new Float64Array(16); counters = new Float64Array(10);
  private proc: Processor; private buf = new Float64Array(ROW * 4096);
  private head = new Uint8Array(0); private inHead = true;
  private pyr = new Pyramid(SPS);
  /** Places in the raw bytes, one a PLACE_STEP: a zoom reads the samples again from there (state/rawzoom.ts). */
  private places: Place[] = []; private pl = new Float64Array(3);
  /** Seconds added to every row time. A trigger capture sets it so its times match the live stream's. */
  shift = 0;
  /** Stream time of a frame sequence number (a trigger capture): sets `shift` from the first frame. */
  align: ((seq: number) => number) | null = null;

  constructor(name: string, proc: Processor, rate: number) { this.name = name; this.proc = proc; this.rate = rate; }

  /** Raw bytes as they land: a live recording or a file read in chunks. The header is taken off the front. */
  push(b: Uint8Array) {
    if (this.inHead) {
      const h = new Uint8Array(this.head.length + b.length); h.set(this.head); h.set(b, this.head.length);
      const k = h.indexOf(10, h.indexOf(10) + 1);
      if (k < 0) { if (h.length > 65536) throw new Error('Not a PowerAnalyzer recording.'); this.head = h; return; }
      const txt = new TextDecoder().decode(h.subarray(0, k + 1));
      if (!txt.startsWith(MAGIC)) throw new Error('Not a PowerAnalyzer recording.');
      try { this.header = JSON.parse(txt.slice(MAGIC.length)); } catch { throw new Error('Recording header is damaged.'); }
      this.inHead = false; this.head = new Uint8Array(0);
      b = h.subarray(k + 1);
    }
    this.bytes += b.length;
    this.proc.feed(b);
    if (!this.out && this.bytes - (this.places[this.places.length - 1]?.byte ?? 0) >= PLACE_STEP) { this.proc.place(this.pl); if (this.pl[0] >= 0) this.places.push({ byte: this.bytes - this.pl[2], run: this.pl[0], agg: this.pl[1] }); }
    if (this.align && this.proc.firstSeq() >= 0) {
      const t = this.align(this.proc.firstSeq());
      if (isFinite(t)) this.shift = t - this.proc.firstTime();
      this.align = null;
    }
    this.drain();
  }

  /** The last place at or before sample `k`, less what the converter reads ahead. */
  placeBefore(k: number): Place | undefined {
    const need = AGG * (k - Math.round(this.shift * SPS) - 20_000), p = this.places;
    let lo = 0, hi = p.length; while (lo < hi) { const m = (lo + hi) >> 1; if (p[m].agg <= need) lo = m + 1; else hi = m; }
    return p[lo - 1];
  }
  /** Bytes behind the header that hold everything up to sample `k` and what the converter reads ahead: to the first place after it. */
  bytesTo(k: number): number {
    const need = AGG * (k - Math.round(this.shift * SPS) + 80_000);
    return this.places.find(p => p.agg >= need)?.byte ?? Infinity;
  }
  /** Shortest step of time the plot can show: a sample where the raw file is there. */
  get finest() { return 1 / (this.source ? SPS : this.rate); }

  /** Number of the first frame and its time here, null before there is one. */
  firstFrame(): { seq: number; t: number } | null { const seq = this.proc.firstSeq(); return seq >= 0 ? { seq, t: this.proc.firstTime() + this.shift } : null; }

  /** A live recording: the header is known, only stream bytes follow. */
  start(h: CapHeader) { this.header = h; this.inHead = false; }

  /** No more data: the last points too. */
  end() { this.proc.finish(); this.drain(); if (this.open) { this.open = false; this.n++; this.pyr.update(this); } }

  /** Rows the engine has finished, into the capture. */
  drain() {
    let k: number;
    while ((k = this.proc.takeLive(this.buf)) > 0) {
      const w = this.out;
      if (!w) { this.addRows(this.buf, k); continue; }
      if (!w.n) w.t0 = this.buf[0] / SPS + this.shift;
      w.n += k; w.t1 = this.buf[(k - 1) * ROW] / SPS + this.shift;
      w.take(this.buf, k);
    }
    addOwn(this.ownL, this.proc.takeOwn(), this.shift);
    addRelays(this.relayL, this.proc.takeRelays(), this.shift);
    this.pyr.update(this); // as the rows land: the first plot of a long capture took over 50 ms in one go
    this.proc.totals(this.totals); this.proc.counters(this.counters);
  }

  /** `k` engine rows. */
  addRows(b: Float64Array, k: number) {
    this.grow(this.n + k + 1);
    for (let j = 0; j < k; j++) {
      const o = j * ROW, i = this.open ? this.n + 1 : this.n;
      this.t[i] = b[o] / SPS + this.shift; this.a[i] = b[o + 1]; this.amin[i] = b[o + 2]; this.amax[i] = b[o + 3];
      this.v[i] = b[o + 4]; this.vmin[i] = b[o + 5]; this.vmax[i] = b[o + 6];
      this.gaps[i] = b[o + 7] > 0 ? 1 : b[o + 7] < 0 ? 3 : b[o + 12] > 0 ? 0 : 2; this.range[i] = b[o + 8];
      this.gapN[i] = Math.abs(b[o + 7]);
      this.p[i] = b[o + 9]; this.pmin[i] = b[o + 10]; this.pmax[i] = b[o + 11]; this.cnt[i] = b[o + 12];
      this.lostN[i] = Math.min(b[o + 13], LOST_MAX); this.skipN[i] = b[o + 14]; this.unmeasN[i] = b[o + 15]; this.fillA[i] = b[o + 16]; this.fillP[i] = b[o + 17];
      if (!this.folds) { this.n++; continue; }
      if (this.open && this.slot(i) === this.slot(this.n)) joinRow(this, this.n, i); else this.n = i;
      this.open = true;
    }
    if (this.folds && this.n >= 2 * MAX_ROWS) this.halve();
  }
  /** For a recording with no set length: at twice MAX_ROWS every two rows become one, so hours take no more memory than
   *  minutes. Its rows are never coarser than those of the file opened again. Set before the first bytes. */
  folds = false;
  /** The row at `n` is being filled. */
  private open = false;
  private slot(i: number) { return Math.floor(Math.round((this.t[i] - this.shift) * SPS) / Math.round(SPS / this.rate)); }
  private halve() {
    this.rate /= 2;
    const all = [this.t, this.a, this.amin, this.amax, this.v, this.vmin, this.vmax, this.p, this.pmin, this.pmax, this.cnt, this.gapN, this.lostN, this.skipN, this.unmeasN, this.fillA, this.fillP, this.gaps, this.range];
    let w = 0;
    for (let j = 1; j <= this.n; j++) {
      if (this.slot(j) === this.slot(w)) joinRow(this, w, j);
      else if (++w !== j) for (const x of all) x[w] = x[j];
    }
    this.n = w; this.pyr = new Pyramid(SPS);
  }
  /** Rows added by hand are all in. */
  rowsDone() { this.pyr.update(this); }

  /** Room for the rows to come, so that none are copied while they land. */
  reserve(rows: number) { this.grow(Math.min(MAX_ROWS, rows)); }

  private grow(need: number) {
    if (need <= this.t.length) return;
    let c = this.t.length; while (c < need) c *= 2;
    const g = <T extends Float64Array | Float32Array | Uint32Array | Uint8Array | Int8Array>(x: T): T => { const y = new (x.constructor as any)(c); y.set(x); return y; };
    this.t = g(this.t); this.a = g(this.a); this.amin = g(this.amin); this.amax = g(this.amax);
    this.v = g(this.v); this.vmin = g(this.vmin); this.vmax = g(this.vmax); this.gaps = g(this.gaps); this.range = g(this.range);
    this.p = g(this.p); this.pmin = g(this.pmin); this.pmax = g(this.pmax); this.cnt = g(this.cnt); this.gapN = g(this.gapN);
    this.lostN = g(this.lostN); this.skipN = g(this.skipN); this.unmeasN = g(this.unmeasN); this.fillA = g(this.fillA); this.fillP = g(this.fillP);
  }

  get t0() { return this.out ? this.out.t0 : this.n ? this.t[0] : 0; }
  get t1() { return this.out ? this.out.t1 : this.n ? this.t[this.n - 1] : 0; }

  /** First row at or after time t. */
  find(t: number) { let lo = 0, hi = this.n; while (lo < hi) { const m = (lo + hi) >> 1; if (this.t[m] < t) lo = m + 1; else hi = m; } return lo; }

  /** Bin rows between t0 and t1 into n columns, with mean/min/max over the span. Gaps stay marked. Read through the
   *  level pyramid: about one block per column, the same numbers as reading every row. */
  cols(t0: number, t1: number, n: number): ColsOut {
    return this.pyr.cols(this, t0, t1, n);
  }

  /** The range of the last row before `t0`, -1 none, and the length of a row, seconds. */
  rangeBefore(t0: number): [number, number] { const i = this.find(t0) - 1, row = 1 / this.rate; return [i >= 0 && t0 - this.t[i] <= 2 * row ? this.range[i] : -1, row]; }

  rangeChanges(t0: number, t1: number): number { return this.pyr.rangeChanges(this, t0, t1); }

  /** Samples without a value in the whole recording, at 400,000 a second as every figure of it. `counters` counts the converter's readings, current and voltage: 2 to 2.5 as many. */
  get missing() { const s = this.cols(this.t0, this.t1, 1).stats; return { lost: s.lost, skipped: s.skipped, unmeasured: s.unmeasured }; }

  /** Bytes held by the rows and by the pyramid (arrays as allocated). */
  memory() {
    const rows = this.t.length * (8 * 10 + 4 * (3 + this.amin.BYTES_PER_ELEMENT) + 2);
    return { rows, pyramid: this.pyr.bytes() };
  }
}

/** Block size for a capture of about `bytes` raw stream bytes: as fine as fits in MAX_ROWS, at most every sample.
 *  The engine takes a whole number of samples per block (factor = 400000 / rate, integer division), so the rate is
 *  given back as 400000 / that factor: a block's length is then exact (a rate like 66755 gave 5-sample blocks, 25 %
 *  shorter than 1 / rate, and every charge counted from 1 / rate came out 20 % high). */
export function blockFor(bytes: number): { engineRate: number; rate: number } {
  const secs = Math.max(1, bytes / BYTES_PER_S);
  const f = Math.min(SPS / 10, Math.max(1, Math.ceil(SPS * secs / MAX_ROWS)));
  const engineRate = Math.floor(SPS / f), factor = Math.max(1, Math.floor(SPS / engineRate));
  return { engineRate, rate: SPS / factor };
}
export const rateFor = (bytes: number) => blockFor(bytes).rate;

export async function newCapture(name: string, sizeHint: number): Promise<Capture> {
  const eng = await loadEngine();
  const { engineRate, rate } = blockFor(sizeHint);
  const cap = new Capture(name, alone(new eng.Processor(engineRate, Avg.Mean, 10, Avg.Off)), rate);
  cap.reserve(Math.ceil(sizeHint / BYTES_PER_S * rate * 1.02));
  return cap;
}

/** A recording of means, read from the bytes behind its header. A row holds as many whole blocks as it takes to stay
 *  under MAX_ROWS, added up exactly. `say`: the share read, 0 to 1. */
export async function captureFromRows(name: string, h: CapHeader, body: Blob[], say?: (share: number) => void): Promise<Capture> {
  const r = h.rows!, total = body.reduce((n, b) => n + b.size, 0), blocks = Math.floor(total / ROW_FILE);
  if (!(r?.every >= 1)) throw new Error('Recording header is damaged.');
  const eng = await loadEngine(), join = Math.max(1, Math.ceil(blocks / MAX_ROWS)), rest = breather();
  const cap = new Capture(name, new eng.Processor(10, Avg.Mean, 10, Avg.Off), SPS / (r.every * join));
  cap.start(h); cap.reserve(Math.ceil(blocks / join) + 1);
  const rd = new RowReader(r.every, join, (b, k) => { cap.addRows(b, k); cap.rowsDone(); });
  let done = 0, told = 0;
  for (const b of body) for (let o = 0; o < b.size; o += 1 << 20) {
    const c = new Uint8Array(await b.slice(o, o + (1 << 20)).arrayBuffer());
    // 64 kB at a time: about 1000 blocks between the looks at the clock
    for (let p = 0; p < c.length; p += 65536) { rd.feed(c.subarray(p, p + 65536)); await rest(); }
    done += c.length;
    if (say && done / total - told >= 0.01) { told = done / total; say(told); }
  }
  rd.end(); cap.rowsDone();
  cap.bytes = done;
  cap.totals.set(rd.totals(r)); cap.counters.set(rd.counters(r));
  return cap;
}

/** Open tabs: the live view is always first and has no capture. */
export interface Tab { id: number; cap: Capture; view: [number, number]; mark: number | null }
export const tabs = signal<Tab[]>([]);
export const activeTab = signal(0); // 0 = Live
let nextId = 1;

/** Open a capture in a new tab, shown from view[0] to view[1]; `mark` is the trigger time. Returns the tab id. */
export function addTab(cap: Capture, view?: [number, number], mark: number | null = null) {
  const id = nextId++;
  const v: [number, number] = view ? [Math.max(cap.t0, view[0]), Math.min(cap.t1, view[1])] : [cap.t0, cap.t1];
  // recorded from power-on: its time counts from the output edge
  const p = cap.header?.powerOn;
  if (mark === null && typeof p === 'number' && p >= 0 && p <= cap.t1 - cap.t0) mark = cap.t0 + p;
  tabs.value = [...tabs.value, { id, cap, view: v[1] > v[0] ? v : [cap.t0, cap.t1], mark }];
  activeTab.value = id;
  return id;
}
export function closeTab(id: number) {
  tabs.value = tabs.value.filter(t => t.id !== id);
  if (activeTab.value === id) activeTab.value = tabs.value.length ? tabs.value[tabs.value.length - 1].id : 0;
}
export function setView(id: number, v: [number, number]) {
  tabs.value = tabs.value.map(t => (t.id === id ? { ...t, view: v } : t));
}

/** The header line pair at the front of a .pacap file: its length in bytes and the header. */
export async function readHead(f: Blob): Promise<{ len: number; h: CapHeader }> {
  const b = new Uint8Array(await f.slice(0, 65536).arrayBuffer());
  const k = b.indexOf(10, b.indexOf(10) + 1);
  const txt = k < 0 ? '' : new TextDecoder().decode(b.subarray(0, k + 1));
  const rows = txt.startsWith(ROWS_MAGIC); // as long as MAGIC
  if (!rows && !txt.startsWith(MAGIC)) throw new Error('Not a PowerAnalyzer recording.');
  let h: CapHeader;
  try { h = JSON.parse(txt.slice(MAGIC.length)) as CapHeader; } catch { throw new Error('Recording header is damaged.'); }
  if (!h || typeof h !== 'object' || Array.isArray(h) || rows !== !!h.rows) throw new Error('Recording header is damaged.');
  return { len: k + 1, h };
}

/** Files saved in parts (name-p01.pacap, name-p02.pacap ...) are joined into one recording; others open alone. */
export function groupParts(files: File[]): File[][] {
  const parts = new Map<string, File[]>(), out: File[][] = [];
  for (const f of files) {
    const m = /^(.*)-p\d{2,}\.pacap$/i.exec(f.name);
    if (m) { const g = parts.get(m[1]) ?? []; g.push(f); parts.set(m[1], g); } else out.push([f]);
  }
  for (const g of parts.values()) out.push(g.sort((a, b) => a.name.localeCompare(b.name, 'en', { numeric: true })));
  return out;
}

/** A file whose recording ended before its first sample is said, not shown as an empty tab. */
export function filled(c: Capture): Capture { if (!c.n) throw new Error(NO_SAMPLES); return c; }
export const NO_SAMPLES = 'No samples in the recording.';

/** Open a recording saved in parts as one tab: every part checked, the raw bytes fed in order, headers left out. */
export async function openParts(files: File[], at?: (share: number) => void): Promise<void> {
  if (files.length === 1) return openFile(files[0], at);
  const heads = await Promise.all(files.map(readHead));
  // what is only known at the end is in the last part
  const first = { ...heads[0].h, firstAt: heads[heads.length - 1].h.firstAt, marks: heads[heads.length - 1].h.marks, outOff: heads[heads.length - 1].h.outOff, own: heads[heads.length - 1].h.own, relays: heads[heads.length - 1].h.relays };
  heads.forEach((x, i) => {
    if (x.h.part !== i + 1) throw new Error(`Part ${i + 1} missing.`);
    if (x.h.started !== first.started || x.h.rows?.every !== first.rows?.every) throw new Error(`${files[i].name} is from another recording.`);
  });
  const name = files[0].name.replace(/-p\d{2,}\.pacap$/i, '');
  const body = files.map((f, i) => f.slice(heads[i].len));
  const total = body.reduce((n, b) => n + b.size, 0);
  const { part: _p, ...h } = { ...first, parts: files.length };
  if (h.rows) {
    h.rows = heads[heads.length - 1].h.rows;
    const c = filled(await captureFromRows(name, h, body, at));
    c.rowFile = new Blob([ROWS_MAGIC + JSON.stringify(h) + '\n', ...body]); c.note = h.note ?? '';
    addTab(c);
    return;
  }
  const cap = await newCapture(name, total);
  cap.start(h);
  const rest = breather();
  let fed = 0;
  for (const b of body) {
    const r = b.stream().getReader();
    for (;;) {
      const { done, value } = await r.read();
      if (done) break;
      cap.push(value);
      at?.((fed += value.length) / total);
      await rest();
    }
  }
  cap.end();
  filled(cap).source = new Blob([new TextEncoder().encode(MAGIC + JSON.stringify(h) + '\n'), ...body]);
  addTab(cap);
}

/** Open a .pacap file: read in chunks, every byte through the engine. */
export async function openFile(f: File, at?: (share: number) => void): Promise<void> {
  const head = await readHead(f);
  if (head.h.rows) { const c = filled(await captureFromRows(f.name.replace(/\.pacap$/i, ''), head.h, [f.slice(head.len)], at)); c.rowFile = f; c.note = head.h.note ?? ''; addTab(c); return; }
  const cap = await newCapture(f.name.replace(/\.pacap$/i, ''), f.size);
  const r = f.stream().getReader();
  // Chunks already read come back without a task in between: hand the thread back every 8 ms, so the page and the
  // live stream keep running while a long file opens (a 1 h file held it for 85 s, and the live engine's queue
  // overflowed when the stream's frames all landed at once afterwards).
  const rest = breather();
  let fed = 0;
  for (;;) {
    const { done, value } = await r.read();
    if (done) break;
    cap.push(value);
    at?.((fed += value.length) / f.size);
    await rest();
  }
  cap.end();
  if (!cap.header) throw new Error('Not a PowerAnalyzer recording.');
  filled(cap).source = f;
  cap.note = cap.header.note ?? '';
  addTab(cap);
}
