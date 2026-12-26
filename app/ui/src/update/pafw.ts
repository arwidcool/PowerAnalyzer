// The firmware file .pafw (firmware/main-h417/include/fw_file.h): one head of 512 B, then the parts, each with its
// SHA-256. Checked here before anything is sent; the unit checks it again on its card. There is no signature.
import { sha256 } from './sha256.ts';

export const BOARD = 'SMU-MAIN-V1';
export const KINDS = { 1: 'display', 2: 'main', 3: 'panel', 4: 'loader', 5: 'pictures' } as const;
export type Kind = (typeof KINDS)[keyof typeof KINDS];
export interface Part { kind: Kind; off: number; bytes: number; crc: number; sha256: string; version: string }
export interface Pafw { version: string; bytes: number; parts: Part[] }
const HEAD = 512, FIRST = 72, PART = 72, MAX = 1024 * 1024;

/** The chip's CRC unit: 32-bit words, polynomial 0x04C11DB7, start 0xFFFFFFFF. */
export function crcWords(b: DataView, bytes: number): number {
  let c = 0xffffffff;
  for (let o = 0; o < bytes; o += 4) {
    c ^= b.getUint32(o, true);
    for (let i = 0; i < 32; i++) c = c & 0x80000000 ? (c << 1) ^ 0x04c11db7 : c << 1;
  }
  return c >>> 0;
}

/** Read and check a file. Throws a sentence for the user. */
export async function readPafw(b: ArrayBuffer): Promise<Pafw> {
  if (b.byteLength < HEAD) throw new Error('Not a firmware file.');
  const v = new DataView(b), u8 = new Uint8Array(b);
  const text = (o: number, n: number) => { let s = ''; for (let i = 0; i < n && u8[o + i]; i++) s += String.fromCharCode(u8[o + i]); return s; };
  if (text(0, 4) !== 'PAFW') throw new Error('Not a firmware file.');
  if (v.getUint32(HEAD - 4, true) !== crcWords(v, HEAD - 4)) throw new Error('File damaged.');
  if (v.getUint32(4, true) !== 1) throw new Error('File too new. Update the app.');
  if (text(16, 16) !== BOARD) throw new Error('File is for another board.');
  if (v.getUint32(8, true) !== b.byteLength || b.byteLength > MAX) throw new Error('File cut short.');
  const n = v.getUint32(12, true), parts: Part[] = [];
  let end = HEAD;
  for (let i = 0; i < n; i++) {
    const at = FIRST + i * PART;
    if (n > 5) throw new Error('File damaged.');
    const p = { kind: KINDS[v.getUint32(at, true) as 1], off: v.getUint32(at + 4, true), bytes: v.getUint32(at + 8, true), crc: v.getUint32(at + 12, true),
      sha256: [...u8.subarray(at + 16, at + 48)].map(x => x.toString(16).padStart(2, '0')).join(''), version: text(at + 48, 24) };
    if (!p.kind || p.off < end || p.off % 512 || !p.bytes || p.bytes % 4 || p.off + p.bytes > b.byteLength || parts.some(q => q.kind === p.kind)) throw new Error('File damaged.');
    if (await sha256(b.slice(p.off, p.off + p.bytes)) !== p.sha256) throw new Error('File damaged.');
    end = p.off + p.bytes;
    parts.push(p);
  }
  const has = (k: Kind) => parts.some(p => p.kind === k);
  if (!n || has('main') !== has('display') || (has('main') && !has('pictures'))) throw new Error('File damaged.');
  return { version: text(32, 40), bytes: b.byteLength, parts };
}
export const partOf = (f: Pafw | null, k: Kind) => f?.parts.find(p => p.kind === k) ?? null;
