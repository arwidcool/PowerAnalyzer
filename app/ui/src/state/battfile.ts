// BATT.TXT, the battery list on the unit's SD card (pure, tests/battfile.test.mjs). Text of fixed lines, read by the
// app and by the unit's screen (firmware src/display/BattFile.h): a head of 64 bytes "PABATT01 count bytes crc",
// then 160 bytes a battery: name 16, id 8, capacity uAh 10, resistance uOhm 10, cut-off mV 5, 21 x 5 mV of one cell.
import type { BattType } from './battmath.ts';

export const BATT_FILE = 'BATT.TXT';
const HEAD = 64, REC = 160;

/** The unit's CRC (panel_crc.h): poly 04C11DB7 over little-endian words, start all ones. */
export function crcWords(b: Uint8Array): number {
  let c = 0xffffffff;
  for (let i = 0; i + 3 < b.length; i += 4) {
    c = (c ^ (b[i] | (b[i + 1] << 8) | (b[i + 2] << 16) | (b[i + 3] << 24))) >>> 0;
    for (let k = 0; k < 32; k++) c = (c & 0x80000000 ? (c << 1) ^ 0x04c11db7 : c << 1) >>> 0;
  }
  return c >>> 0;
}

const num = (v: number, n: number) => {
  const s = String(Math.round(v));
  if (s.length > n || !/^\d+$/.test(s)) throw new Error(`BATT.TXT: ${v} does not fit ${n} digits`);
  return s.padStart(n, '0');
};

export function encodeBatts(types: BattType[]): string {
  const body = types.map(t => {
    if (t.name.length > 13 || t.id.length > 8 || t.curve.length !== 21 || /[^ -~]/.test(t.name + t.id)) throw new Error(`BATT.TXT: ${t.name} does not fit`);
    return `${t.name.padEnd(16)}${t.id.padEnd(8)}${num(t.capAh * 1e6, 10)}${num(t.res * 1e6, 10)}${num(t.cut * 1000, 5)}${t.curve.map(v => num(v * 1000, 5)).join('')}`.padEnd(REC - 1) + '\n';
  }).join('');
  const crc = crcWords(new TextEncoder().encode(body)).toString(16).padStart(8, '0');
  return `PABATT01 ${num(types.length, 3)} ${num(REC, 4)} ${crc}`.padEnd(HEAD - 1) + '\n' + body;
}

/** null: not a battery file, or damaged. */
export function parseBatts(text: string): BattType[] | null {
  const m = /^PABATT01 (\d{3}) 0160 ([0-9a-f]{8})/.exec(text);
  const count = m ? Number(m[1]) : 0, body = text.slice(HEAD, HEAD + count * REC);
  if (!m || !count || body.length !== count * REC || crcWords(new TextEncoder().encode(body)) !== parseInt(m[2], 16)) return null;
  const out: BattType[] = [];
  for (let i = 0; i < count; i++) {
    const r = body.slice(i * REC, (i + 1) * REC);
    const n = (at: number, len: number) => (/^\d+$/.test(r.slice(at, at + len)) ? Number(r.slice(at, at + len)) : NaN);
    const t: BattType = { id: r.slice(16, 24).trim(), name: r.slice(0, 16).trim(), capAh: n(24, 10) / 1e6, res: n(34, 10) / 1e6, cut: n(44, 5) / 1000,
      curve: Array.from({ length: 21 }, (_, k) => n(49 + k * 5, 5) / 1000) };
    if (!t.name || !(t.capAh > 0) || !isFinite(t.res) || !isFinite(t.cut) || !t.curve.every((v, k) => isFinite(v) && (!k || v >= t.curve[k - 1]))) return null;
    out.push(t);
  }
  return out;
}
