// The logic section without the screen: settings and their checks, hex entry, the commands of the unit's DIGital group
// (docs/LOGIC-FIRMWARE-SPEC.md), what decoded items read as, and the short forms of the Console tab. Pure.

export type Proto = 'UART' | 'I2C' | 'SPI';
export const PROTOS: Proto[] = ['UART', 'I2C', 'SPI'];
/** Bus signal of each line, as wired in the unit. */
export const BUS_PINS = ['SPI CS', 'SPI SCK', 'SPI MISO', 'SPI MOSI', 'I2C SDA', 'I2C SCL', 'UART TX', 'UART RX'];
export const PROTO_MASK: Record<Proto, number> = { SPI: 0x0f, I2C: 0x30, UART: 0xc0 };
export const MAX_BYTES = 264;
/** Bytes in one answer of DIG:UART:READ? and DIG:UART:TREAd?. */
export const READ_MAX = 256, TIMED_MAX = 192;
/** What the unit's dividers and buffers can do (firmware board/DigIo.h). */
export const BAUD = [3100, 12_500_000] as const, SPI_HZ = [781_250, 50_000_000] as const, I2C_HZ = [10_000, 1_000_000] as const;
/** Samples of the lines per second, and samples a bit needs (spec section 8). */
export const LOGIC_SPS = 400_000, PER_BIT = 4, UART_PER_BIT = 3.4;

export interface UartSet { tx: number; rx: number; /** 0: Auto. */ baud: number; bits: 7 | 8; parity: 'N' | 'E' | 'O'; stop: 1 | 2; inv: boolean }
export interface I2cSet { sda: number; scl: number; hz: number }
export interface SpiSet { cs: number; sck: number; miso: number; mosi: number; hz: number; mode: 0 | 1 | 2 | 3; order: 'MSB' | 'LSB'; act: 'LOW' | 'HIGH' }
export interface DecSet { proto: Proto; show: 'text' | 'hex'; uart: UartSet; i2c: I2cSet; spi: SpiSet }
export const DEC_DEF: DecSet = {
  proto: 'UART', show: 'text',
  uart: { tx: 6, rx: 7, baud: 0, bits: 8, parity: 'N', stop: 1, inv: false },
  i2c: { sda: 4, scl: 5, hz: 100_000 },
  spi: { cs: 0, sck: 1, miso: 2, mosi: 3, hz: 100_000, mode: 0, order: 'MSB', act: 'LOW' },
};
export interface SendSet {
  proto: Proto; as: 'text' | 'hex'; end: '' | 'LF' | 'CR' | 'CRLF'; every: number;
  uart: { baud: number; bits: 7 | 8; parity: 'N' | 'E' | 'O'; stop: 1 | 2 };
  i2c: { hz: number; addr: string; n: number };
  spi: { hz: number; mode: 0 | 1 | 2 | 3; order: 'MSB' | 'LSB'; cs: 'LOW' | 'HIGH' | 'NONE' };
  /** What the log shows, and the width of its text beside the hex, percent. */
  show: 'text' | 'hex' | 'both'; split: number;
}
export const SEND_DEF: SendSet = {
  proto: 'UART', as: 'text', end: 'LF', every: 1000,
  uart: { baud: 115200, bits: 8, parity: 'N', stop: 1 }, i2c: { hz: 100_000, addr: '48', n: 2 }, spi: { hz: 1_000_000, mode: 0, order: 'MSB', cs: 'LOW' },
  show: 'both', split: 62,
};
export const SPLIT = [25, 80] as const;

/** Settings read from storage or a project: values that are not allowed go back to the default. */
function pick<T extends object>(def: T, x: any, ok: { [K in keyof T]?: (v: any) => boolean }): T {
  const o = { ...def };
  if (x && typeof x === 'object') for (const k of Object.keys(def) as (keyof T)[]) { const f = ok[k]; if (f && f(x[k])) o[k] = x[k]; }
  return o;
}
const of = (...a: unknown[]) => (v: unknown) => a.includes(v);
const int = (lo: number, hi: number) => (v: unknown) => Number.isInteger(v) && (v as number) >= lo && (v as number) <= hi;
const line = int(0, 7), line0 = int(-1, 7);
export function readDec(x: any): DecSet {
  return {
    proto: of(...PROTOS)(x?.proto) ? x.proto : DEC_DEF.proto, show: x?.show === 'hex' ? 'hex' : 'text',
    uart: pick(DEC_DEF.uart, x?.uart, { tx: line0, rx: line0, baud: int(0, 1e6), bits: of(7, 8), parity: of('N', 'E', 'O'), stop: of(1, 2), inv: of(true, false) }),
    i2c: pick(DEC_DEF.i2c, x?.i2c, { sda: line, scl: line, hz: int(1, 1e7) }),
    spi: pick(DEC_DEF.spi, x?.spi, { cs: line0, sck: line, miso: line0, mosi: line0, hz: int(1, 1e8), mode: of(0, 1, 2, 3), order: of('MSB', 'LSB'), act: of('LOW', 'HIGH') }),
  };
}
export function readSend(x: any): SendSet {
  return {
    proto: of(...PROTOS)(x?.proto) ? x.proto : SEND_DEF.proto, as: x?.as === 'hex' ? 'hex' : 'text',
    end: of('', 'LF', 'CR', 'CRLF')(x?.end) ? x.end : SEND_DEF.end, every: int(EVERY_MIN, 3_600_000)(x?.every) ? x.every : SEND_DEF.every,
    uart: pick(SEND_DEF.uart, x?.uart, { baud: int(...BAUD), bits: of(7, 8), parity: of('N', 'E', 'O'), stop: of(1, 2) }),
    i2c: pick(SEND_DEF.i2c, x?.i2c, { hz: int(...I2C_HZ), addr: v => typeof v === 'string' && v.length < 8, n: int(1, MAX_BYTES) }),
    spi: pick(SEND_DEF.spi, x?.spi, { hz: int(...SPI_HZ), mode: of(0, 1, 2, 3), order: of('MSB', 'LSB'), cs: of('LOW', 'HIGH', 'NONE') }),
    show: of('text', 'hex', 'both')(x?.show) ? x.show : SEND_DEF.show, split: int(...SPLIT)(x?.split) ? x.split : SEND_DEF.split,
  };
}
export const EVERY_MIN = 50;

/** What the decoder needs before it can run, or null. */
export function decFault(d: DecSet): string | null {
  if (d.proto === 'UART') return d.uart.tx < 0 && d.uart.rx < 0 ? 'Choose a pin.' : d.uart.tx === d.uart.rx ? 'TX and RX are the same pin.' : null;
  if (d.proto === 'I2C') return d.i2c.sda === d.i2c.scl ? 'SDA and SCL are the same pin.' : null;
  const s = d.spi, p = [s.cs, s.sck, s.miso, s.mosi].filter(x => x >= 0);
  return s.miso < 0 && s.mosi < 0 ? 'Choose MISO or MOSI.' : new Set(p).size < p.length ? 'Two signals share a pin.' : null;
}
/** The decoder settings as the engine takes them (pa-wasm logic.rs `setDecoder`). */
export function decCode(d: DecSet): Float64Array {
  const u = d.uart, s = d.spi;
  return Float64Array.from(d.proto === 'UART' ? [1, u.tx, u.rx, u.baud, u.bits, 'NEO'.indexOf(u.parity), u.stop, +u.inv]
    : d.proto === 'I2C' ? [2, d.i2c.sda, d.i2c.scl] : [3, s.cs, s.sck, s.miso, s.mosi, s.mode, +(s.order === 'MSB'), +(s.act === 'HIGH')]);
}
/** Lines the decoder reads. */
export const decMask = (d: DecSet) => (d.proto === 'UART' ? [d.uart.tx, d.uart.rx] : d.proto === 'I2C' ? [d.i2c.sda, d.i2c.scl] : [d.spi.cs, d.spi.sck, d.spi.miso, d.spi.mosi])
  .reduce((m, p) => (p >= 0 ? m | 1 << p : m), 0);
/** Name of what a line carries for this decoder. */
export function decRole(d: DecSet, p: number): string {
  if (d.proto === 'UART') return p === d.uart.tx ? 'TX' : p === d.uart.rx ? 'RX' : '';
  if (d.proto === 'I2C') return p === d.i2c.sda ? 'SDA' : p === d.i2c.scl ? 'SCL' : '';
  return p === d.spi.cs ? 'CS' : p === d.spi.sck ? 'SCK' : p === d.spi.miso ? 'MISO' : p === d.spi.mosi ? 'MOSI' : '';
}
/** Said when a bit of this speed has too few samples. UART starts anew at each byte: 115200 baud reads (tests/logic.rs). */
export function tooFast(proto: Proto, hz: number): string | null {
  const need = proto === 'UART' ? UART_PER_BIT : PER_BIT;
  if (!(hz > 0) || LOGIC_SPS / hz >= need) return null;
  return `${speedText(proto, hz)} has ${+(LOGIC_SPS / hz).toFixed(1)} samples a bit. Decoding needs ${need}.`;
}
export const speedText = (p: Proto, hz: number) => (p === 'UART' ? `${Math.round(hz)} baud` : hz >= 1e6 ? `${+(hz / 1e6).toPrecision(4)} MHz` : `${+(hz / 1e3).toPrecision(4)} kHz`);

/* ---------- decoded items ---------- */
export const K = { Data: 0, Start: 1, Restart: 2, Stop: 3, AddrW: 4, AddrR: 5, Break: 6, Fault: 7 } as const;
const E = { frame: 1, parity: 2, nack: 4, short: 8, cut: 16, clock: 32 };
export const ERR_BITS = 63;
export const errText = (kind: number, err: number) => [
  err & E.frame && (kind === K.Break ? 'Line held low' : 'Framing'), err & E.parity && 'Parity', err & E.nack && (kind === K.Data ? 'No acknowledge' : 'No answer'),
  err & E.short && 'Cut short', err & E.cut && 'Samples lost', err & E.clock && 'Clock idles wrong',
].filter(Boolean).join(', ');
export const hex2 = (v: number) => v.toString(16).toUpperCase().padStart(2, '0');
const NAMES: Record<number, string> = { 0: 'NUL', 7: 'BEL', 8: 'BS', 9: 'TAB', 10: 'LF', 13: 'CR', 27: 'ESC', 32: 'space', 127: 'DEL' };
export const charText = (v: number) => NAMES[v] ?? (v > 32 && v < 127 ? String.fromCharCode(v) : hex2(v));
/** What a box or a row says. */
export function itemText(kind: number, val: number, show: 'text' | 'hex'): string {
  switch (kind) {
    case K.Start: return 'Start'; case K.Restart: return 'Restart'; case K.Stop: return 'Stop';
    case K.AddrW: return `${hex2(val)} write`; case K.AddrR: return `${hex2(val)} read`;
    case K.Break: return 'Break'; case K.Fault: return '?';
  }
  return show === 'hex' ? hex2(val) : charText(val);
}
export const laneText = (p: Proto, lane: number) => (p === 'UART' ? (lane ? 'RX' : 'TX') : p === 'SPI' ? (lane ? 'MISO' : 'MOSI') : '');
const q = (s: string) => (/[",\n]/.test(s) ? `"${s.replace(/"/g, '""')}"` : s);
/** Decoded items as CSV, times in seconds. */
export function itemsCsv(p: Proto, it: Float64Array, sps = LOGIC_SPS): string {
  const o = ['time_s,length_s,line,kind,hex,text,error'];
  for (let i = 0; i < it.length; i += 6) {
    const [t0, t1, kind, lane, val, err] = it.subarray(i, i + 6), byte = kind === K.Data || kind === K.AddrW || kind === K.AddrR;
    o.push([(t0 / sps).toFixed(7), ((t1 - t0) / sps).toFixed(7), laneText(p, lane), kind === K.Data ? 'Data' : itemText(kind, val, 'hex').replace(/^\w\w (?=write|read)/, 'Address '),
      byte ? hex2(val) : '', kind === K.Data ? charText(val) : '', errText(kind, err & ERR_BITS)].map(q).join(','));
  }
  return o.join('\n') + '\n';
}

/* ---------- bytes ---------- */
export class EntryError extends Error {}
/** "9F 00 00", "9f0000", "0x9F, 0x00": pairs of hex digits, or single digits when alone. */
export function parseHex(s: string): number[] {
  const out: number[] = [];
  for (const w of s.trim().split(/[\s,;]+/).filter(Boolean)) {
    const h = w.replace(/^0x/i, '').replace(/h$/i, '');
    if (!/^[0-9a-f]+$/i.test(h)) throw new EntryError(`${w} is not hex.`);
    if (h.length === 1) { out.push(parseInt(h, 16)); continue; }
    if (h.length % 2) throw new EntryError(`${w} has an odd number of digits.`);
    for (const x of h.match(/../g)!) out.push(parseInt(x, 16));
  }
  if (!out.length) throw new EntryError('No bytes.');
  return out;
}
/** Text as UTF-8, with \n \r \t \0 \\ and \x41. */
export function parseText(s: string): number[] {
  const out: number[] = [], enc = new TextEncoder();
  for (let i = 0; i < s.length;) {
    if (s[i] === '\\') {
      const m = /^\\(?:([nrt0\\])|x([0-9a-f]{2}))/i.exec(s.slice(i));
      if (!m) throw new EntryError(`${s.slice(i, i + 2)} is not known.`);
      out.push(m[2] ? parseInt(m[2], 16) : { n: 10, r: 13, t: 9, 0: 0, '\\': 92 }[m[1].toLowerCase()]!);
      i += m[0].length; continue;
    }
    const c = String.fromCodePoint(s.codePointAt(i)!); out.push(...enc.encode(c)); i += c.length;
  }
  return out;
}
export const ENDS = { '': [], LF: [10], CR: [13], CRLF: [13, 10] } as Record<SendSet['end'], number[]>;
export function parseAddr(s: string): number {
  const h = s.trim().replace(/^0x/i, '');
  if (!/^[0-9a-f]{1,2}$/i.test(h) || parseInt(h, 16) > 0x7f) throw new EntryError('Address 00 to 7F.');
  return parseInt(h, 16);
}
export const toHex = (b: ArrayLike<number>) => Array.from(b, hex2).join('');
export const spaced = (b: ArrayLike<number>) => Array.from(b, hex2).join(' ');
export const asText = (b: ArrayLike<number>) => Array.from(b, v => (v > 31 && v < 127 ? String.fromCharCode(v) : '.')).join('');
export function fromHex(s: string): number[] {
  const t = s.trim().replace(/"/g, '');
  if (!/^(?:[0-9a-f]{2})*$/i.test(t)) throw new Error(`Bad answer: ${t.slice(0, 40)}`);
  return (t.match(/../g) ?? []).map(x => parseInt(x, 16));
}

/* ---------- commands ---------- */
function room(b: number[]) { if (b.length > MAX_BYTES) throw new EntryError(`${b.length} bytes. ${MAX_BYTES} at most.`); return toHex(b); }
const count = (n: number) => { if (!Number.isInteger(n) || n < 1 || n > MAX_BYTES) throw new EntryError(`Read 1 to ${MAX_BYTES} bytes.`); return n; };
export const cmd = {
  uartConf: (u: SendSet['uart']) => `DIG:UART:CONF ${u.baud},${u.bits},${u.parity},${u.stop}`,
  i2cConf: (hz: number) => `DIG:I2C:CONF ${hz}`,
  spiConf: (s: SendSet['spi']) => `DIG:SPI:CONF ${s.hz},${s.mode},${s.order},${s.cs}`,
  /** More than one command when the bytes need it. */
  uartWrite: (b: number[]) => { const o: string[] = []; for (let i = 0; i < b.length; i += MAX_BYTES) o.push(`DIG:UART:WRIT ${toHex(b.slice(i, i + MAX_BYTES))}`); return o; },
  spi: (b: number[]) => `DIG:SPI:TRAN? ${room(b)}`,
  i2cWrite: (a: number, b: number[]) => `DIG:I2C:WRIT ${a},${room(b)}`,
  i2cRead: (a: number, n: number) => `DIG:I2C:READ? ${a},${count(n)}`,
  i2cWriteRead: (a: number, n: number, b: number[]) => `DIG:I2C:WRRD? ${a},${count(n)},${room(b)}`,
};
/** Answer of DIG:UART:READ?: bytes lost, framing and parity errors, bytes. */
export function readUart(s: string): { lost: number; bad: number; bytes: number[] } {
  const m = /^\s*(\d+)\s*,\s*(\d+)\s*,?\s*([0-9a-f]*)\s*$/i.exec(s.replace(/"/g, ''));
  if (!m) throw new Error(`Bad answer: ${s.slice(0, 40)}`);
  return { lost: +m[1], bad: +m[2], bytes: fromHex(m[3]) };
}
/** Answer of DIG:I2C:SCAN?: numbers, or NONE. */
export function readScan(s: string): number[] {
  const t = s.trim().replace(/"/g, '');
  if (!t || /^NONE$/i.test(t)) return [];
  return t.split(',').map(x => { const v = Number(x.trim()); if (!x.trim() || !Number.isInteger(v) || v < 0 || v > 127) throw new Error(`Bad answer: ${t.slice(0, 40)}`); return v; });
}

/* ---------- console ---------- */
export type Short = { bus: Proto; lines: string[]; /** How to read the answer. */ ans: 'none' | 'bytes' | 'scan' };
export const SHORT_HELP = ['uart hello', 'i2c scan', 'i2c 3C w 00 AF', 'i2c 3C r 2', 'i2c 3C wr 2 00', 'spi 9F 00 00'];
/** "uart hello", "i2c 3C r 2", "spi 9F 00". Null: not one of these. */
export function shortForm(line: string): Short | null {
  const m = /^\s*(uart|i2c|spi)(?:\s+([\s\S]*?))?\s*$/i.exec(line);
  if (!m) return null;
  const rest = m[2] ?? '';
  switch (m[1].toLowerCase()) {
    case 'uart': { const b = parseText(rest); if (!b.length) throw new EntryError('uart hello'); return { bus: 'UART', lines: cmd.uartWrite(b), ans: 'none' }; }
    case 'spi': if (!rest) throw new EntryError('spi 9F 00 00'); return { bus: 'SPI', lines: [cmd.spi(parseHex(rest))], ans: 'bytes' };
  }
  if (/^scan$/i.test(rest)) return { bus: 'I2C', lines: ['DIG:I2C:SCAN?'], ans: 'scan' };
  const a = /^(\S+)\s+(wr|w|r)\s+([\s\S]+)$/i.exec(rest);
  if (!a) throw new EntryError('i2c scan, i2c 3C w 00 AF, i2c 3C r 2');
  const ad = parseAddr(a[1]), op = a[2].toLowerCase();
  if (op === 'w') return { bus: 'I2C', lines: [cmd.i2cWrite(ad, parseHex(a[3]))], ans: 'none' };
  const n = /^(\d+)(?:\s+([\s\S]+))?$/.exec(a[3]);
  if (!n || (op === 'r') !== !n[2]) throw new EntryError(op === 'r' ? 'i2c 3C r 2' : 'i2c 3C wr 2 00');
  return { bus: 'I2C', lines: [op === 'r' ? cmd.i2cRead(ad, +n[1]) : cmd.i2cWriteRead(ad, +n[1], parseHex(n[2]))], ans: 'bytes' };
}
