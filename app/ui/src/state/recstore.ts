// The browser's private folder for recordings (OPFS recordings/), the notes about each file, and what a closed or
// crashed run left in it. Nothing in here is ever deleted without the user's yes.
import { effect } from '@preact/signals';
import RecWorker from './recwrite.worker.ts?worker&inline';
import { tabs, activeTab, type Capture } from './capture';
import { headLen } from './cropmath';
import { recKey } from './reckey';
import { fileEnd, TAIL, type Flag, type Left } from './crashlist';
import { ROW_FILE, rowsEnd, rowsSeconds } from './rowfile';
import { desk } from '@/link/desktop';

const KEY = 'pa.recs';
export const readFlags = (): Record<string, Flag> => { try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; } };
export function setFlag(file: string, f: Partial<Flag> | null) {
  const m = readFlags();
  if (f) m[file] = { ...m[file], ...f }; else delete m[file];
  try { localStorage.setItem(KEY, JSON.stringify(m)); } catch { /* the file is still offered, without its notes */ }
}

/** The private folder, null where the browser has none (plain HTTP). */
export async function recDir(): Promise<FileSystemDirectoryHandle | null> {
  try { return await (await navigator.storage.getDirectory()).getDirectoryHandle('recordings', { create: true }); } catch { return null; }
}

/* ---------- one window per file: a lock held as long as this page lives ---------- */
const lockName = (f: string) => `pa-rec:${f}`;
const mine = new Set<string>();
/** Mark a file as in use by this page, so another window never offers or deletes it. */
export function holdFile(file: string) {
  if (mine.has(file) || !navigator.locks) return;
  mine.add(file);
  void navigator.locks.request(lockName(file), () => new Promise<void>(() => { /* until the page is gone */ }));
}
async function inUse(): Promise<Set<string>> {
  const q = navigator.locks ? await navigator.locks.query() : null;
  return new Set((q?.held ?? []).map(l => l.name ?? '').filter(n => n.startsWith('pa-rec:')).map(n => n.slice(7)));
}

/* ---------- files behind open tabs ---------- */
const files = new Map<Capture, string>();
/** This recording lives in a file of ours: its tab's view and whether it is open are noted for a reopen. */
export function linkFile(cap: Capture, file: string) { files.set(cap, file); holdFile(file); note(); }
export const fileOf = (cap: Capture) => files.get(cap);
let last = '';
function note() {
  if (!files.size) return;
  const m = readFlags();
  for (const [cap, file] of files) {
    const t = tabs.value.find(x => x.cap === cap);
    m[file] = { ...m[file], closed: !t, view: t?.view ?? m[file]?.view, active: !!t && activeTab.value === t.id, key: recKey(cap.header) };
  }
  const s = JSON.stringify(m);
  if (s === last) return;
  last = s;
  try { localStorage.setItem(KEY, s); } catch { /* as above */ }
}
effect(note);

/* ---------- writing ---------- */
export interface Writer { write(b: Uint8Array): void; /** The file as it is on the disk, with the error when a write failed. */ close(): Promise<{ file: File; error: Error | null }> }
/** A file written in place by a worker. `fail` is called once when the disk refuses. */
export async function openWriter(dir: FileSystemDirectoryHandle, file: string, fail: (e: Error) => void): Promise<Writer> {
  const w = new RecWorker({ name: 'poweranalyzer-record' });
  let ok: (() => void) | null = null, bad: ((e: Error) => void) | null = null, dead: Error | null = null;
  const wait = () => new Promise<void>((r, j) => { if (dead) { j(dead); return; } ok = r; bad = j; });
  const broke = (e: Error) => { if (dead) return; dead = e; if (bad) bad(e); else fail(e); ok = bad = null; };
  w.onmessage = e => { if (e.data.k === 'failed') broke(new Error(e.data.error)); else { const r = ok; ok = bad = null; r?.(); } };
  w.onerror = e => broke(new Error(e.message || 'Recording worker stopped.'));
  const opened = wait(); w.postMessage({ k: 'open', name: file });
  try { await opened; } catch (e) { w.terminate(); throw e; }
  return {
    write(b) { if (dead) return; const c = new Uint8Array(b); w.postMessage({ k: 'write', b: c }, [c.buffer]); },
    async close() {
      const had = dead;
      dead = null;
      const done = wait(); w.postMessage({ k: 'close' });
      try { await done; } finally { w.terminate(); }
      return { file: await (await dir.getFileHandle(file)).getFile(), error: had };
    },
  };
}

/* ---------- reading on the desktop ---------- */
const PIECE = 8 << 20;
export const deskRead = (file: string) => async (a: number, b: number) => new Uint8Array(await desk<ArrayBuffer>('rec_read', { file, from: a, len: b - a }));
/** The first `size` bytes of a recording in Documents. */
export const deskBlob = (file: string, size: number, say: (share: number) => void) => pieces(deskRead(file), size, say);
/** A file the desktop app reads, as a blob. */
export async function pieces(read: (a: number, b: number) => Promise<Uint8Array>, size: number, say: (share: number) => void): Promise<Blob> {
  const parts: Blob[] = [];
  for (let o = 0; o < size; o += PIECE) { parts.push(new Blob([await read(o, Math.min(size, o + PIECE)) as Uint8Array<ArrayBuffer>])); say(Math.min(1, (o + PIECE) / size)); }
  return new Blob(parts);
}

/* ---------- what is left ---------- */
export async function measure(size: number, read: (a: number, b: number) => Promise<Uint8Array>): Promise<{ end: number; seconds: number }> {
  const head = await read(0, Math.min(size, 65536)), hl = headLen(head);
  if (hl < 0) return { end: size, seconds: 0 };
  const m = rowsEnd(head, hl, size);
  if (m) return m.end > hl ? { end: m.end, seconds: rowsSeconds(await read(hl, hl + ROW_FILE), await read(m.end - ROW_FILE, m.end), m.every) } : { end: hl, seconds: 0 };
  return fileEnd(await read(hl, Math.min(size, hl + 8192)), hl, await read(Math.max(0, size - TAIL), size), size);
}
const reader = (f: Blob) => async (a: number, b: number) => new Uint8Array(await f.slice(a, b).arrayBuffer());
export async function listLeft(): Promise<{ files: Left[]; inUse: Set<string> }> {
  const d = await recDir();
  if (!d) return { files: [], inUse: new Set() };
  const used = await inUse(), out: Left[] = [];
  for await (const [n, h] of (d as unknown as { entries(): AsyncIterable<[string, FileSystemFileHandle]> }).entries()) {
    if (h.kind !== 'file' || used.has(n) || !/\.pacap$/i.test(n)) continue;
    const f = await h.getFile();
    out.push({ file: n, bytes: f.size, at: f.lastModified, ...(await measure(f.size, reader(f))) });
  }
  return { files: out, inUse: used };
}
export async function leftFile(name: string): Promise<File> { return (await (await recDir())!.getFileHandle(name)).getFile(); }
export async function deleteLeft(name: string) { await (await recDir())!.removeEntry(name); setFlag(name, null); }
