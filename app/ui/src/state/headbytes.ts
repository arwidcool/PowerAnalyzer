// The two text lines at the front of a .pacap file. Pure, tests/headbytes.test.mjs.
import type { CapHeader } from './capture';
import { ROWS_MAGIC } from './rowfile.ts';

const MAGIC = 'PACAP1\n';
/** Every reader looks for the header in the first 64 KiB. */
export const HEAD_MAX = 65536;
/** Room a desktop recording leaves at the front, so its header can be written again at the stop. */
export const HEAD_ROOM = 61440;

/** The header with what fits: the lists that grow with a recording go first, the user's marks last. `cut`: something is left out. */
export function headerFit(h: CapHeader, room = 0): { b: Uint8Array<ArrayBuffer>; cut: boolean } {
  const g: CapHeader = { ...h };
  for (const k of ['relays', 'own', 'outOff', 'marks'] as const) {
    try { return { b: headerBytes(g, room), cut: k !== 'relays' }; } catch { delete g[k]; }
  }
  return { b: headerBytes(g, room), cut: true };
}

/** The header lines. `room`: filled with spaces up to this many bytes, which JSON leaves out when read. */
export function headerBytes(h: CapHeader, room = 0): Uint8Array<ArrayBuffer> {
  const b = new TextEncoder().encode((h.rows ? ROWS_MAGIC : MAGIC) + JSON.stringify(h));
  const n = Math.max(b.length + 1, room);
  if (n > (room || HEAD_MAX)) throw new Error('Note and marks are too long.');
  const out = new Uint8Array(n).fill(32);
  out.set(b); out[n - 1] = 10;
  return out;
}
