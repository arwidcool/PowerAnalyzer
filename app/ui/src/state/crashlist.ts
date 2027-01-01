// What a closed or crashed run left behind (screen 74). Pure: file heads and tails in, rows out.
const MAGIC = 0x31534150, HDR = 64;

/** Last bytes of a file that surely hold a whole frame (a frame is at most 64 kB). */
export const TAIL = 200_000;

interface Fr { at: number; bytes: number; seq: number; first: number; n: number; sps: number }
function frameAt(b: Uint8Array, p: number): Fr | null {
  if (b.length - p < HDR || b[p] !== 0x50) return null;
  const v = new DataView(b.buffer, b.byteOffset + p);
  if (v.getUint32(0, true) !== MAGIC) return null;
  const bytes = v.getUint32(8, true);
  if (bytes < HDR || bytes > 65536) return null;
  return { at: p, bytes, seq: v.getUint32(12, true), first: v.getUint32(20, true), n: v.getUint16(24, true), sps: v.getUint32(40, true) || 800_000 };
}

export interface FileEnd {
  /** Bytes from the file's start to the end of its last whole frame. */
  end: number;
  /** Length in seconds, from the frames' own counters. */
  seconds: number;
}
/** Where a recording's last whole frame ends. `head` starts at byte `headLen` of the file, `tail` ends the file. */
export function fileEnd(head: Uint8Array, headLen: number, tail: Uint8Array, size: number): FileEnd {
  let a = frameAt(head, 0); const base = size - tail.length;
  if (!a) return { end: Math.min(headLen, size), seconds: 0 };
  // Frames without samples have no place of their own: the time runs from the first to the last one with samples.
  for (let q = a.bytes; !a.n && q < head.length;) { const f = frameAt(head, q); if (!f) break; if (f.n) a = f; q += f.bytes; }
  let last: Fr | null = null, full: Fr | null = null, p = 0;
  while (p + HDR <= tail.length) {
    const f = base + p >= headLen ? frameAt(tail, p) : null;
    if (!f) { p++; continue; }
    if (p + f.bytes > tail.length) {
      // a cut frame, or the magic by chance inside sample data: only a cut frame ends the search
      if (last && last.at + last.bytes === p) break;
      p++; continue;
    }
    last = f; if (f.n) full = f; p += f.bytes;
  }
  if (!last) return { end: headLen, seconds: 0 };
  if (!full || !a.n) return { end: base + last.at + last.bytes, seconds: 0 };
  const seq = ((full.seq - a.seq) >>> 0) * a.n + full.n;
  // sample numbers count lost samples too, but start over at 2^32: the frame count says how often
  let total = seq;
  if (full.first !== a.first) { const d = ((full.first - a.first) >>> 0) + full.n; total = d + Math.max(0, Math.round((seq - d) / 2 ** 32)) * 2 ** 32; }
  return { end: base + last.at + last.bytes, seconds: total / a.sps };
}

/** What the app noted about a recording file while it ran. */
export interface Flag { /** Stopped the normal way. */ saved?: boolean; /** Asked about before. */ seen?: boolean; closed?: boolean; view?: [number, number]; active?: boolean; key?: string }
export interface Left { file: string; bytes: number; end: number; seconds: number; at: number }
export interface Row extends Left { name: string; /** Being recorded when the run ended. */ unfinished: boolean; saved: boolean; on: boolean }
const DAY = 864e5;

/** The files to ask about, newest first. A file in use by another window is left alone. A recording the user closed
 *  is asked about after a day, unticked: it takes disk space, and it is never cleared without asking. */
export function offerList(files: Left[], flags: Record<string, Flag>, inUse: Set<string>, now: number): Row[] {
  const rows = files.filter(f => !inUse.has(f.file)).map(f => {
    const g = flags[f.file] ?? {};
    return { ...f, name: f.file.replace(/\.pacap$/i, ''), unfinished: !g.saved && !g.seen, saved: !!g.saved, on: !g.closed };
  }).sort((a, b) => Number(b.unfinished) - Number(a.unfinished) || b.at - a.at);
  return rows.some(r => r.on || now - r.at > DAY) ? rows : [];
}
export const sizeText = (b: number) => (b >= 1e9 ? `${(b / 1e9).toFixed(2)} GB` : b >= 1e6 ? `${(b / 1e6).toFixed(1)} MB` : `${Math.max(1, Math.round(b / 1e3))} kB`);
/** "12 min 08 s, 1.77 GB" */
export function lengthText(s: number): string {
  if (!(s > 0)) return 'No samples';
  if (s < 59.995) return `${s.toFixed(2)} s`;
  const r = Math.round(s), h = Math.floor(r / 3600), p = (n: number) => String(n).padStart(2, '0');
  return h ? `${h} h ${p(Math.floor(r / 60) % 60)} min` : `${Math.floor(r / 60)} min ${p(r % 60)} s`;
}
