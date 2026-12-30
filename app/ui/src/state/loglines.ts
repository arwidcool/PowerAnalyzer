// What the log of the logic port shows: the entries' bytes as lines of text, each with its own bytes. Pure.
import type { Entry } from './logic.ts';
import { hex2, spaced } from './logicmath.ts';

/** A run of text, or one byte that does not print (`x`). */
export type Part = { s: string; x?: number };
const NAMES: Record<number, string> = { 0: 'NUL', 7: 'BEL', 8: 'BS', 10: 'LF', 13: 'CR', 27: 'ESC', 127: 'DEL' };
const utf8 = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true });
const HIDDEN = /(?![\u200C\u200D])[\p{Cc}\p{Cf}\p{Zl}\p{Zp}]/u;

/** Bytes after a terminal colour code (ESC [ ... m) that starts at `i`, or `i` when there is none. */
function colour(b: number[], i: number): number {
  if (b[i] !== 27 || b[i + 1] !== 91) return i;
  let j = i + 2;
  while ((b[j] >= 48 && b[j] <= 59)) j++;
  return b[j] === 109 ? j + 1 : i;
}
/** The text of bytes: UTF-8 where it is valid, colour codes left out, every other byte that does not print by itself. */
export function textParts(b: number[]): Part[] {
  const out: Part[] = [];
  let s = '';
  const flush = () => { if (s) out.push({ s }); s = ''; };
  const code = (x: number) => { flush(); out.push({ s: NAMES[x] ?? hex2(x), x }); };
  for (let i = 0; i < b.length;) {
    const c = colour(b, i);
    if (c > i) { i = c; continue; }
    const v = b[i], n = v >= 0xf0 ? 4 : v >= 0xe0 ? 3 : v >= 0xc2 ? 2 : 1;
    if (n > 1) {
      let ch: string | null = null;
      try { ch = utf8.decode(Uint8Array.from(b.slice(i, i + n))); } catch { /* not UTF-8 */ }
      if (ch !== null && i + n <= b.length && !HIDDEN.test(ch)) { s += ch; i += n; continue; }
    }
    if (v === 9 || (v > 31 && v < 127)) s += String.fromCharCode(v); else code(v);
    i++;
  }
  flush();
  return out;
}
/** Copied and saved text: a byte that does not print as \xNN. */
export const partsText = (p: Part[]) => p.map(x => (x.x === undefined ? x.s : `\\x${hex2(x.x)}`)).join('');

/** Lines of bytes, ended by LF, CR LF or CR: start, end of the text, end with the line end. */
export function lineSpans(b: number[]): [number, number, number][] {
  const out: [number, number, number][] = [];
  let a = 0;
  for (let i = 0; i < b.length; i++) {
    if (b[i] !== 10 && b[i] !== 13) continue;
    const end = b[i] === 13 && b[i + 1] === 10 ? i + 2 : i + 1;
    out.push([a, i, end]); a = end; i = end - 1;
  }
  if (a < b.length) out.push([a, b.length, b.length]);
  return out;
}

/** A line without an end goes on in a piece that comes within this time, ms. */
export const JOIN_MS = 2000;
const JOIN_BYTES = 4096;
/** Whether the received piece that starts with `first` goes on the line of `have`. */
export function joins(have: number[], first: number, gap: number): boolean {
  const last = have[have.length - 1];
  if (last === 13) return first === 10;
  return last !== 10 && gap < JOIN_MS && have.length < JOIN_BYTES;
}

export interface Row {
  key: string; at: number; k: Entry['k']; bus: Entry['bus']; bytes: number[];
  /** Null: the bytes are not text (addresses of a scan). */
  parts: Part[] | null;
  /** What the entry says of itself, on its first line. */
  label?: string;
  /** First line shown of its entry: has the time. */
  head: boolean;
}
/** The rows of the log. UART bytes are lines of a terminal; I2C and SPI bytes are split only when all of them read as text. */
export function logRows(log: Entry[]): Row[] {
  const out: Row[] = [];
  let shown = -1;
  for (let i = 0; i < log.length;) {
    const first = log[i++], group = [first];
    let bytes = first.bytes;
    if (first.k === 'got' && first.bus === 'UART' && bytes.length) {
      for (let prev = first, n = log[i]; n && n.k === 'got' && n.bus === 'UART' && n.bytes.length && joins(bytes, n.bytes[0], n.at - (prev.end ?? prev.at)); prev = n, n = log[++i]) {
        group.push(n); bytes = bytes.concat(n.bytes);
      }
    }
    const scan = first.bus === 'I2C' && first.text === 'Addresses found';
    let spans = lineSpans(bytes);
    if (!spans.length || scan || (first.bus !== 'UART' && textParts(bytes.filter(v => v !== 10 && v !== 13)).some(p => p.x !== undefined))) spans = [[0, bytes.length, bytes.length]];
    // the entry that holds the first byte of a line
    let g = 0, from = 0;
    spans.forEach(([a, end, next], line) => {
      while (g < group.length - 1 && a >= from + group[g].bytes.length) from += group[g++].bytes.length;
      const e = group[g];
      out.push({ key: `${e.id}.${a - from}`, at: e.at, k: e.k, bus: e.bus, bytes: bytes.slice(a, next), parts: scan ? null : textParts(bytes.slice(a, end)), label: line ? undefined : first.text, head: e.id !== shown });
      shown = e.id;
    });
  }
  return out;
}

export const stamp = (t: number) => `${new Date(t).toTimeString().slice(0, 8)}.${String(t % 1000).padStart(3, '0')}`;
export const WORD: Record<Entry['k'], string> = { sent: 'Sent', got: 'Got', err: 'Error', note: '' };
/** The log as copied and saved: one line of the file for each row, tabs between time, bus, word, hex, text and label. */
export const logText = (rows: Row[]) => rows.map(r => [stamp(r.at), r.bus, WORD[r.k], spaced(r.bytes), r.parts ? partsText(r.parts) : '', r.label ?? ''].join('\t')).join('\n');
