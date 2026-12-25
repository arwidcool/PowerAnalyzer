// Demo unit: arguments read as strictly as the firmware reads them (src/net/Scpi.cpp number(), value(), boolean(),
// choice(), address()), with its error codes, so a command form the unit would refuse is refused here too.
import { unitFile } from '../state/unitinfo.ts';

export class ScpiError extends Error { code: number; constructor(code: number, msg: string) { super(msg); this.code = code; } }
const TEXT: Record<number, string> = {
  [-102]: 'Syntax error', [-104]: 'Data type error', [-108]: 'Parameter not allowed', [-109]: 'Missing parameter',
  [-113]: 'Undefined header', [-131]: 'Invalid suffix', [-200]: 'Execution error', [-203]: 'another page drives the unit',
  [-221]: 'Settings conflict', [-222]: 'Data out of range', [-224]: 'Illegal parameter value', [-250]: 'Mass storage error',
  [-252]: 'Missing media', [-256]: 'File name not found', [-257]: 'File name error',
};
export const err = (code: number, why?: string) => new ScpiError(code, `${why ?? TEXT[code]}.`);
export const conflict = (why: string) => err(-221, why);

export type U = '' | 'V' | 'A' | 'S' | 'W' | 'H' | 'O' | '%';
const NUM = /^([+-]?)(\d+\.?\d*|\.\d+)(E[+-]?\d+)?\s*(.*)$/i;
/** A number with its unit: 'H' is Ah, 'O' Ohm. Millionths are the smallest step; without a unit whole numbers. */
export function number(s: string, unit: U): number {
  const m = NUM.exec(s); if (!m) throw err(-104);
  let v = Number(m[2] + (m[3] ?? '')), t = m[4].trim().toUpperCase();
  if (t) {
    if (!unit) throw err(-131);
    if (unit !== 'O' && /^[MUNK]/.test(t)) { v *= { M: 1e-3, U: 1e-6, N: 1e-9, K: 1e3 }[t[0]]!; t = t.slice(1); }
    if (t !== (unit === 'O' ? 'OHM' : unit === 'H' ? 'AH' : unit)) throw err(-131);
  }
  v = unit ? Math.round(v * 1e6) / 1e6 : Math.round(v);
  if (m[1] === '-' && v) throw err(-222);
  return v;
}
const one = (a: string[]) => { if (!a.length || a[0] === '') throw err(-109); if (a.length > 1) throw err(-104); return a[0]; };
export function value(a: string[], unit: U, lo: number, hi: number, def = lo): number {
  const s = one(a);
  if (/^MIN(IMUM)?$/i.test(s)) return lo;
  if (/^MAX(IMUM)?$/i.test(s)) return hi;
  if (/^DEF(AULT)?$/i.test(s)) return def;
  const v = number(s, unit);
  if (v < lo - 1e-9 || v > hi + 1e-9) throw err(-222);
  return v;
}
export function onOff(a: string[]): boolean { const s = one(a); return /^ON$/i.test(s) || (!/^OFF$/i.test(s) && number(s, '') !== 0); }
/** One of the words, `CLOSed`: short or long. The short form comes back. */
export function choice(a: string[], words: string[]): string {
  const s = one(a).toUpperCase(), w = words.find(x => s === x.toUpperCase() || s === x.replace(/[a-z]/g, ''));
  if (!w) throw err(-224);
  return w.replace(/[a-z]/g, '');
}
export function address(a: string[], mask: boolean): string {
  const v = one(a).replace(/^(["'])(.*)\1$/, '$2'), p = v.split('.').map(Number);
  if (!/^\d{1,3}(\.\d{1,3}){3}$/.test(v) || p.some(x => x > 255)) throw err(-104);
  const low = ~(p[0] * 2 ** 24 + p[1] * 65536 + p[2] * 256 + p[3]) >>> 0;
  if (mask ? low === 0xffffffff || low < 3 || (low & (low + 1)) !== 0 : p[0] === 0 || p[0] === 127 || p[0] > 223) throw err(-222);
  return v;
}
export const none = (a: string[]) => { if (a.length) throw err(-108); };
export const micro = (v: number) => v.toFixed(6);

/** The demo's card: more than one page of MMEM:CAT?. */
export class DemoCard {
  files = [['PA.VER', 612, '2026-12-22'], ['INDEX.HTM', 2114, '2026-12-22'], ['APP.JS', 412_873, '2026-12-22'], ['FONTS.BIN', 188_416, '2026-12-20'],
    ...Array.from({ length: 21 }, (_, i) => [`CLIP${String(i + 1).padStart(2, '0')}.PAV`, 81_920 + i * 4096, `2026-12-${String(i % 22 + 1).padStart(2, '0')}`])] as [string, number, string][];
  list(args: string): string {
    const from = args ? number(args, '') : 0;
    return this.files.slice(from, from + 20).map(f => `"${f[0]}",${f[1]},${f[2]}`).join(',') || '"",0,0';
  }
  remove(args: string) {
    if (!args) throw err(-109);
    const q = /^["']/.test(args), n = (q ? args.slice(1, -1) : args).toUpperCase();
    if (q && !(args.length > 1 && args.endsWith(args[0]))) throw err(-102);
    if (!/^[A-Z0-9_~-]{1,8}(\.[A-Z0-9_~-]{1,3})?$/.test(n)) throw err(-257);
    if (unitFile(n)) throw conflict('the unit needs this file');
    if (!this.files.some(f => f[0] === n)) throw err(-256);
    this.files = this.files.filter(f => f[0] !== n);
  }
}
