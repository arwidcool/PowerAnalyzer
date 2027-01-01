// Recording: the raw stream bytes go to disk the moment they land, exactly as the unit sent them (owner: raw
// samples first, data is used when it lands). The same bytes feed a capture, so the recording opens as a tab the
// moment it stops.
//   desktop: Rust writes the bytes it pulls (src-tauri record_start / record_stop), Documents\PowerAnalyzer.
//   browser: written to the browser's own disk space as the bytes come (state/recstore.ts), saved to Downloads at the stop. On plain HTTP
//            there is no such space: saved as downloads in parts of PART_BYTES, joined again by File > Open.
import { cutOwn } from './ownspan.ts';
import { cutRelays } from './relays.ts';
import { effect, signal } from '@preact/signals';
import { isDesktop } from '@/link/desktop';
import { headerBytes, headerFit, HEAD_ROOM } from './headbytes';
import { MAGIC, newCapture, captureFromRows, readHead, addTab, Capture, NO_SAMPLES, type CapHeader } from './capture';
import { encodeRows, rowsHead, ROW_FILE, REC_RATES } from './rowfile';
import { loadEngine } from '@/engine/wasm';
import { Avg } from '@/engine/types';
import { link, readout } from './stream';
import { unit, faultList, faultWhy, trips, faultLog, ext, outMode, rangeKept } from './unit';
import { headExtra } from './rechead';
import { noteNotice } from './notices';
import { busyNote, showToast } from './ui';
import { seqAt } from '@/engine/live/client';
import { liveClock, isoAt, stamp } from './clock';
import { marks, relMarks, storeRunning } from './marks';
import { outLog } from './outlog';
import { edgeRow } from './poweron';
import { deskBlob, recDir, openWriter, holdFile, setFlag, linkFile, type Writer } from './recstore';

export type RecMode = 'timed' | 'manual';
/** Recording settings, kept between starts. */
export const recMode = signal<RecMode>((localStorage.getItem('pa.recMode') as RecMode) || 'timed');
export const recLength = signal(parseFloat(localStorage.getItem('pa.recLength') ?? '') || 10);
/** Blocks per second of mean, min and max. 0: every sample. */
export const recRate = signal(REC_RATES.find(r => r === Number(localStorage.getItem('pa.recRate'))) ?? 0);
export function setRecRate(r: number) { recRate.value = r; try { localStorage.setItem('pa.recRate', String(r)); } catch { /* this session only */ } }
/** Longest timed recording in seconds: 36 h with every sample, 20 days with means. */
export const recMax = (rate: number) => (rate ? 20 * 86400 : 36 * 3600);
/** The running recording, null when none. */
export const rec = signal<{ name: string; started: number; bytes: number; where: string; /** Blocks per second, 0 every sample. */ rate: number } | null>(null);
export const recError = signal<string | null>(null);

/** Browser recording without a save dialog: one part per this many bytes (about 55 s at 400 kSPS). */
export const PART_BYTES = 128 * 1024 * 1024;
/** Of a recording of means a part is an hour at most: that much is lost when the page goes away. */
let partBytes = PART_BYTES;

/** `close` takes the header as it is at the end: the start of the first sample is known by then. */
interface Sink { write(b: Uint8Array): void; close(h: CapHeader): Promise<string> }
/** The saved file of a one-file browser recording: the tab keeps it as its raw source (Crop, Downsample, Export). */
let lastSource: Blob | null = null;
/** Its file in the private folder (browser) or in Documents (desktop), offered again after a crash. */
let lastFile = '';
let size = 0, sizeAt = 0, recAt = 0, parts = 1;
/** Live time less the recording's own time, NaN until its first frame is placed. */
let offset = NaN, placed = false;
let sink: Sink | null = null, cap: Capture | null = null, stopTimer = 0 as unknown as ReturnType<typeof setTimeout>;

async function tauri<T>(cmd: string, args?: Record<string, unknown>): Promise<T> {
  const { invoke } = await import('@tauri-apps/api/core');
  return invoke<T>(cmd, args);
}

async function tauriBytes(cmd: string, b: Uint8Array): Promise<void> {
  const { invoke } = await import('@tauri-apps/api/core');
  await invoke(cmd, b);
}

/** Another reader of the raw stream (the I/V sweep), null when there is none. */
export const rawTap = signal<((b: Uint8Array) => void) | null>(null);

/** Called by the stream for every chunk of raw bytes. `inFile`: desktop only, true when Rust wrote this chunk to the
 *  file, so the tab holds exactly the bytes of the file. */
export function recordBytes(b: Uint8Array, inFile?: boolean | 'fail') {
  rawTap.peek()?.(b);
  if (!cap) return;
  if (cap.out) { cap.push(b); place(); full(); return; }
  if (inFile === 'fail') { recError.value = 'Disk write failed. Recording stopped.'; stopRecording(); return; }
  if (inFile === undefined) { if (!sink) return; sink.write(b); } else if (!inFile) return;
  cap.push(b);
  place();
  size += b.length;
  tell();
  full();
}
/** Seconds of samples a timed recording holds at its end, 0 until stopped. The clock of the page alone gave up to 15 ms less. */
let want = 0;
function full() { if (want && cap && cap.t1 - cap.t0 >= want) { want = 0; void stopRecording(); } }
/** When the first sample came, in the live stream's time. */
function place() {
  if (!cap) return;
  const f = placed ? null : cap.firstFrame(), mine = cap;
  if (f) { placed = true; seqAt(f.seq).then(t => { if (cap === mine) offset = t - f.t; }, () => { /* the link is gone: the start stays the click */ }); }
}
function tell() {
  const now = performance.now();
  if (rec.value && now - sizeAt >= 100) { sizeAt = now; rec.value = { ...rec.value, bytes: size }; }
}

/** The rows of a recording of means on their way to the file: 64 at a time, or what a second brought. */
function rowSink(c: Capture) {
  let wait: Uint8Array[] = [], n = 0, at = performance.now();
  const flush = () => {
    if (!n || !sink) return;
    const b = new Uint8Array(n); let o = 0;
    for (const w of wait) { b.set(w, o); o += w.length; }
    wait = []; n = 0; at = performance.now();
    sink.write(b); size += b.length; tell();
  };
  c.out = { n: 0, t0: 0, t1: 0, take(r, k) { const b = encodeRows(r, k); wait.push(b); n += b.length; if (n >= 64 * ROW_FILE || performance.now() - at > 1000) flush(); } };
  return flush;
}
let rowsOut: () => void = () => undefined;

/** Called once by the app. */
export function watchRunningMarks() { effect(() => { marks.value; if (cap && isFinite(offset) && rec.peek()) storeRunning(cap, offset); }); }

/** The settings of now, as a recording keeps them. */
export function liveHeader(): CapHeader {
  const u = unit.peek();
  return { app: 'PowerAnalyzer', version: __PA_VERSION__, unit: `${u.model ?? ''} ${u.serial ?? ''}`.trim() || link.peek()?.where || '',
    started: new Date().toISOString(), setV: u.setV, limitA: u.limitA,
    ...headExtra({ firmware: u.firmware, rangeAuto: u.rangeAuto, range: rangeKept.peek() >= 0 ? rangeKept.peek() : readout.peek().range, cal: ext.peek()['CAL:STAT'], low: ext.peek()['CURR:RANG:LOW'], mid: ext.peek()['CURR:RANG:MID'], mode: outMode.peek() }) };
}

/** The running recording looks for the output edge at its stop. */
let fromPowerOn = false;

/** `manual`: until stopped, whatever the record mode (a sequence records its steps this way). `powerOn`: the output comes
 *  on while it runs, and its time counts from there. */
export async function startRecording(manual = false, powerOn = false) {
  if (rec.value || !link.value || opening) return;
  opening = open(manual, powerOn);
  try { await opened(); } finally { opening = null; }
}
/** The stamp counts whole seconds: a second recording in one gets a number, it would be written over the first. */
const names = new Set<string>();
function freshName(s: string) { let n = s; for (let k = 2; names.has(n); k++) n = `${s}-${k}`; names.add(n); return n; }
/** The start while its file is being opened: another start waits for nothing, a stop waits for it. */
let opening: Promise<void> | null = null;
const opened = async () => { await opening; };
async function open(manual: boolean, powerOn: boolean) {
  if (faultList.value.length) { showToast(trips.value.length ? 'Recording refused: clear the fault first.' : faultWhy(), 5000, { kind: 'error' }); return; }
  recError.value = null; size = 0; sizeAt = 0; parts = 1; offset = NaN; placed = false; fromPowerOn = powerOn;
  const header = liveHeader();
  // a sequence keeps every sample: its results are read from them. So does a start-up: its edge is one sample
  const rate = manual || powerOn ? 0 : recRate.value;
  if (rate) header.rows = rowsHead(rate);
  partBytes = rate ? Math.min(PART_BYTES, 3600 * rate * ROW_FILE) : PART_BYTES;
  recAt = Date.now();
  const head = headerBytes(header);
  const name = freshName(`capture-${stamp()}`);
  const desktop = isDesktop() && link.value?.kind === 'desktop';
  try {
    const expect = recMode.value === 'timed' && !manual ? Math.min(recLength.value, recMax(rate)) * 2_430_000 : 60 * 2_430_000;
    if (rate) {
      cap = new Capture(name, new (await loadEngine()).Processor(rate, Avg.Mean, 10, Avg.Off), rate);
      rowsOut = rowSink(cap);
    } else { cap = await newCapture(name, expect); cap.folds = true; }
    cap.start(header);
    if (desktop) {
      rec.value = { name, started: Date.now(), bytes: 0, where: '', rate };
      const where = await tauri<string>('record_start', { name, header: Array.from(headerBytes(header, HEAD_ROOM)), rows: !!rate });
      // Rust writes the raw bytes it pulls. Means are made here and handed over in order.
      let chain: Promise<void> = Promise.resolve(), bad: Error | null = null;
      const hand = (b: Uint8Array) => { chain = chain.then(() => (bad ? undefined : tauriBytes('record_rows', b))).catch(e => { if (bad) return; bad = e instanceof Error ? e : new Error(String(e)); recError.value = 'Disk write failed. Recording stopped.'; void stopRecording(); }); };
      sink = { write(b) { if (rate) hand(b); }, async close(h) {
        await chain;
        // the file is closed whatever happens to the header
        let b: number[] | null = null;
        try { b = Array.from(fit(h, HEAD_ROOM)); } catch (e) { recError.value = `Recording saved without its marks: ${(e as Error).message}`; }
        return tauri<string>('record_stop', { header: b });
      } };
      rec.value = { ...rec.value, where };
    } else {
      sink = await browserSink(name, head);
      rec.value = { name, started: Date.now(), bytes: 0, where: 'download', rate };
    }
  } catch (e) {
    sink = null; cap = null; rec.value = null;
    recError.value = `Recording not started: ${(e as Error).message}`;
    return;
  }
  if (recMode.value !== 'timed' || manual) return;
  want = Math.min(recLength.value, recMax(rate));
  // Without samples the clock ends it.
  stopTimer = setTimeout(stopRecording, (want * 1.001 + 2) * 1000);
}

/** One end at a time: a second Stop waits for the first. It went on at once, and the first then hid the recording started after it. */
let closing: Promise<void> | null = null;
export const stopRecording = () => (closing ??= close().finally(() => { closing = null; }));
async function close() {
  if (opening) await opened(); // else at once: another unit ends it (stream.ts start), and right behind this call the clock and the marks are those of the new one
  clearTimeout(stopTimer); want = 0;
  const s = sink, c = cap;
  if (s && c?.out) { c.end(); rowsOut(); } // the last rows go out before the file is closed
  sink = null; cap = null;
  if (!s || !c) { rec.value = null; return; }
  let where = '';
  if (!c.out) c.end();
  const h: CapHeader = { ...c.header! };
  if (h.rows) h.rows = { ...h.rows, counters: Array.from(c.counters), rms: [c.totals[3], c.totals[14], c.totals[15]], corrected: !c.uncorrected };
  // a lost link leaves the start unknown: the time of the click stays
  const firstAt = (c.out ? c.out.n : c.n) ? isoAt(liveClock.at(c.t0 + offset)) : undefined;
  if (firstAt) h.firstAt = firstAt;
  const m = isFinite(offset) ? relMarks(0, c.t0 + offset, c.t1 + offset) : [];
  if (m.length) h.marks = m;
  if (isFinite(offset)) { h.outOff = outLog.spans(c.t0 + offset, c.t1 + offset); }
  if (h.rows) { h.own = cutOwn(c.own, c.t0, c.t1); h.relays = cutRelays(c.relays, c.t0, c.t1); }
  if (fromPowerOn && !c.out) {
    const i = edgeRow(c.v, c.n, h.setV);
    if (i >= 0) h.powerOn = c.t[i] - c.t0;
    else showToast('No power-on in the recording.', 5000, { kind: 'warn' });
  }
  c.header = h;
  try { where = await s.close(h); } catch (e) { recError.value = `Recording not saved: ${(e as Error).message}`; }
  rec.value = null;
  if (c.out) { await openMeans(c.name, where); return; }
  if (lastSource) c.source = lastSource;
  lastSource = null;
  if (where) c.name = where.split(/[\\/]/).pop()!.replace(/\.pacap$/i, '');
  c.faults = faultLog.peek().filter(f => f.at >= recAt).length;
  if (where && !recError.peek()) noteNotice(parts > 1 ? `Recording saved in ${parts} parts` : 'Recording saved', 'ok', `${c.name}, ${(size / 1e6).toFixed(size < 1e7 ? 1 : 0)} MB${parts > 1 ? '. Open them together.' : '.'}`);
  if (isDesktop() && where) lastFile = where.split(/[\\/]/).pop()!;
  if (!c.n) { recError.value ??= NO_SAMPLES; lastFile = ''; return; }
  addTab(c);
  if (lastFile) linkFile(c, lastFile);
  lastFile = '';
}

/** The tab of a recording of means, read from its file: nothing of it was kept in memory. */
async function openMeans(was: string, where: string) {
  const file = where ? where.split(/[\\/]/).pop()! : '', name = file.replace(/\.pacap$/i, '') || was, faults = faultLog.peek().filter(f => f.at >= recAt).length;
  const src = lastSource, mine = isDesktop() ? file : lastFile; lastSource = null; lastFile = '';
  if (where && !recError.peek()) noteNotice(parts > 1 ? `Recording saved in ${parts} parts` : 'Recording saved', 'ok', `${name}, ${(size / 1e6).toFixed(size < 1e7 ? 1 : 0)} MB${parts > 1 ? '. Open them together.' : '.'}`);
  const say = (s: number) => { busyNote.value = `Opening ${name}, ${Math.round(s * 100)} %`; };
  try {
    const blob = src ?? (isDesktop() && file ? await deskBlob(file, HEAD_ROOM + size, say) : null);
    if (!blob) return; // several parts in Downloads: the page cannot read them back
    const head = await readHead(blob), c = await captureFromRows(name, head.h, [blob.slice(head.len)], say);
    if (!c.n) throw new Error(NO_SAMPLES);
    c.rowFile = blob; c.faults = faults;
    addTab(c);
    if (mine) linkFile(c, mine);
  } catch (e) { showToast(`${name} not opened: ${(e as Error).message}`, 6000, { kind: 'error' }); } finally { busyNote.value = null; }
}

/** For a browser whose worker cannot write in place: the file is only there once it is closed. */
async function streamWriter(dir: FileSystemDirectoryHandle, file: string, fail: (e: Error) => void): Promise<Writer> {
  const h = await dir.getFileHandle(file, { create: true }), w = await h.createWritable();
  let bad: Error | null = null, chain: Promise<void> = Promise.resolve();
  const failed = (e: Error) => { if (!bad) { bad = e; fail(e); } };
  return {
    write(b) { const c = new Uint8Array(b) as Uint8Array<ArrayBuffer>; chain = chain.then(() => (bad ? undefined : w.write(c))).catch(failed); },
    async close() { await chain; await w.close(); return { file: await h.getFile(), error: bad }; },
  };
}

/** The header as it is at the end. What it cannot hold is said, the samples are saved all the same. */
function fit(h: CapHeader, room = 0) { const { b, cut } = headerFit(h, room); if (cut) recError.value = 'Recording saved without its marks.'; return b; }
const parts_ = (n: number) => { parts = n; };
async function browserSink(name: string, head: Uint8Array<ArrayBuffer>): Promise<Sink> {
  // Straight to the browser's own disk space, so Record starts at once and a long recording needs no memory. Saved to
  // Downloads when it stops. No dialog first: nothing was recorded until it was answered.
  const store = await recDir();
  if (store) {
    const file = `${name}.pacap`;
    let bad: Error | null = null;
    const failed = (e: Error) => { if (bad) return; bad = e; recError.value = `Disk write failed: ${e.message}`; void stopRecording(); };
    let w: Writer;
    holdFile(file);
    try { w = await openWriter(store, file, failed); }
    catch (e) { showToast(`Not crash-safe here: ${(e as Error).message}`, 6000, { kind: 'warn' }); w = await streamWriter(store, file, failed); }
    setFlag(file, {});
    w.write(head);
    return {
      write: b => w.write(b),
      async close(h) {
        const r = await w.close(), full = new Blob([fit(h), r.file.slice(head.length)], { type: 'application/octet-stream' }); lastSource = full; lastFile = file;
        const a = document.createElement('a'); a.href = URL.createObjectURL(full); a.download = file; a.click();
        setTimeout(() => URL.revokeObjectURL(a.href), 600_000);
        if (r.error) throw r.error;
        setFlag(file, { saved: true });
        return file;
      },
    };
  }
  // No such space (the unit's plain-HTTP page): the bytes are saved in parts of PART_BYTES as each fills, so memory
  // holds one part at most. Every part starts with the header and its number; File > Open joins the parts again.
  let base = JSON.parse(new TextDecoder().decode(head).slice(MAGIC.length)) as CapHeader;
  let parts: BlobPart[] = [], size = 0, n = 0;
  const save = (last: boolean) => {
    const many = n > 0 || !last;
    n++;
    const h = fit(many ? { ...base, part: n } : base);
    const file = many ? `${name}-p${String(n).padStart(2, '0')}.pacap` : `${name}.pacap`;
    const a = document.createElement('a');
    const blob = new Blob([h as Uint8Array<ArrayBuffer>, ...parts], { type: 'application/octet-stream' });
    if (!many) lastSource = blob;
    a.href = URL.createObjectURL(blob);
    a.download = file; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 30_000);
    if (n === 1 && many) showToast('Long recording: saved in parts. Allow multiple downloads.', 6000);
    parts = []; size = 0;
    return file;
  };
  return {
    write(b) { parts.push(new Uint8Array(b) as Uint8Array<ArrayBuffer>); size += b.length; if (size >= partBytes) save(false); },
    async close(h) { base = h; const f = save(true); parts_(n); return n > 1 ? name : f; },
  };
}
