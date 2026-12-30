// What the logic lines and the decoder say on screen: which lines are read for a bus, the pulse under the pointer, the
// messages as rows. Pure, tests/logicview.test.mjs.
import { DEC_DEF, ERR_BITS, K, LOGIC_SPS, PER_BIT, PROTOS, PROTO_MASK, asText, decMask, spaced, type DecSet, type Proto } from './logicmath.ts';
import { plainText, type BusMsg } from './busmsg.ts';

/* ---------- the logic port as it stands on the front of the unit ---------- */
export type Signal = number | 'GND' | 'VCC_EXT';
export interface PortPin { pin: number; sig: Signal; row: 'lower' | 'upper'; col: number }
/** 2 x 5 pins seen from the front, board side down (netlist and board: H2; hardware manual, Logic port). Pin 1 is in the
 *  lower row at the left, odd pins lower, even pins upper. Columns count from the left. */
export const PORT: PortPin[] = ([6, 7, 0, 1, 2, 3, 4, 5, 'GND', 'VCC_EXT'] as Signal[])
  .map((sig, i) => ({ pin: i + 1, sig, row: i % 2 ? 'upper' : 'lower', col: i >> 1 }));
export const sigName = (s: Signal) => (typeof s === 'number' ? `D${s}` : s);
/** Where a pin is drawn: the left column, the step between columns, the two rows. */
export const PORT_AT = { x0: 109, dx: 56, upper: 45, lower: 71 };
export const pinAt = (p: PortPin) => ({ x: PORT_AT.x0 + p.col * PORT_AT.dx, y: PORT_AT[p.row] });
/** The pins with what each goes to on the device for these wires. Null: not needed. */
export function portPins(use: { pin: number; to: string }[]): (PortPin & { name: string; to: string | null })[] {
  return PORT.map(p => ({ ...p, name: sigName(p.sig), to: p.sig === 'GND' ? 'GND' : p.sig === 'VCC_EXT' ? 'supply'
    : use.filter(x => x.pin === p.sig).map(x => x.to).join('/') || null }));
}
/** The pins the Send view uses for a bus, which are fixed. */
export const sendWires = (proto: Proto) => wires({ ...DEC_DEF, proto }).sort((a, b) => a.pin - b.pin);

/** The lines the unit samples together: those of one bus. Which of these groups holds the pins of the decoder. Null: none. */
export function groupFor(d: DecSet): Proto | null {
  const need = decMask(d), has = (p: Proto) => !(need & ~PROTO_MASK[p]);
  return has(d.proto) ? d.proto : PROTOS.find(has) ?? null;
}
export const groupOf = (line: number): Proto => PROTOS.find(p => PROTO_MASK[p] >> line & 1)!;
/** What the lines sampled are read as: the bus chosen when its pins are among them. */
export const readAs = (d: DecSet, listen: Proto): Proto => (decMask(d) && !(decMask(d) & ~PROTO_MASK[listen]) ? d.proto : listen);

/** Where each pin of the decoder goes on the device. */
export function wires(d: DecSet): { pin: number; to: string }[] {
  const all: [number, string][] = d.proto === 'UART' ? [[d.uart.tx, 'RX'], [d.uart.rx, 'TX']] : d.proto === 'I2C' ? [[d.i2c.sda, 'SDA'], [d.i2c.scl, 'SCL']]
    : [[d.spi.cs, 'CS'], [d.spi.sck, 'SCK'], [d.spi.mosi, 'MOSI'], [d.spi.miso, 'MISO']];
  return all.filter(x => x[0] >= 0).map(([pin, to]) => ({ pin, to }));
}
/** Fastest clock that reads, I2C and SPI. */
export const CLOCK_MAX = LOGIC_SPS / PER_BIT;

/* ---------- the pulse under the pointer ---------- */
export interface Cols { from: number; per: number; high: ArrayLike<number>; low: ArrayLike<number>; flag: ArrayLike<number> }
/** Closer than one sample a column: the columns between two samples hold the level of the one before. Changes `v`. */
export function holdCols(v: { per: number; high: Uint8Array; low: Uint8Array; flag: Uint8Array }) {
  if (v.per >= 1) return;
  let now = -1;   // the levels after the last column, a bit for each line
  for (let c = 0; c < v.high.length; c++) {
    if (v.flag[c]) { now = -1; continue; }
    const h = v.high[c], l = v.low[c], both = h & l;
    if (!(h | l)) { if (now >= 0) { v.high[c] = now; v.low[c] = ~now; } continue; }
    // A column with a change in it holds both levels, and there is one change in it at most.
    now = h & ~both | (now < 0 ? 0 : ~now & both);
  }
}
/** Level of a line in a column: 1, 0, 2 both, -1 not known. */
export const colLevel = (v: Cols, pin: number, c: number) => {
  if (c < 0 || c >= v.high.length || v.flag[c]) return -1;
  const h = v.high[c] >> pin & 1, l = v.low[c] >> pin & 1;
  return h && l ? 2 : h ? 1 : l ? 0 : -1;
};
/** Samples `a` to `b` with one level, `c`: where that level comes back. Null: out of sight. */
export interface Pulse { pin: number; high: boolean; a: number | null; b: number | null; c: number | null }
/** Columns looked into for one pulse. */
const LOOKS = 12;
/** The pulse of a line at sample `s`, to the sample. `get`: single samples as columns, from the engine. */
export async function pulseAt(v: Cols, pin: number, s: number, get: (from: number, n: number) => Promise<Cols | null>): Promise<Pulse | null> {
  let looks = 0;
  const colOf = (x: number) => Math.floor((x - v.from) / v.per);
  const fine = async (c: number) => {
    if (++looks > LOOKS) return null;
    const from = Math.floor(v.from + c * v.per), r = await get(from, Math.ceil(v.per) + 1);
    return r && r.from === from && r.per === 1 ? r : null;
  };
  s = Math.floor(s);
  const c0 = colOf(s); let level = colLevel(v, pin, c0);
  if (level < 0) return null;
  if (level === 2) { const f = await fine(c0); level = f ? colLevel(f, pin, s - f.from) : -1; if (level < 0) return null; }
  /** First sample from `x` on in direction `dir` that is not at `at`. */
  const other = async (x: number, dir: 1 | -1, at: number): Promise<number | null> => {
    for (let c = colOf(x); ; c += dir) {
      const l = colLevel(v, pin, c);
      if (l < 0) return null;
      if (l === at) continue;
      const f = await fine(c); if (!f) return null;
      const n = f.high.length, x0 = dir > 0 ? Math.max(0, x - f.from) : Math.min(n - 1, x - f.from);
      for (let i = x0; i >= 0 && i < n; i += dir) { const q = colLevel(f, pin, i); if (q < 0) return null; if (q !== at) return f.from + i; }
    }
  };
  const left = await other(s, -1, level), b = await other(s, 1, level);
  return { pin, high: level === 1, a: left === null ? null : left + 1, b, c: b === null ? null : await other(b, 1, 1 - level) };
}
const r3 = (x: number) => String(+x.toPrecision(3));
/** A short time: "52.5 µs", "1.0425 ms". */
export function gapText(s: number): string {
  const a = Math.abs(s);
  return a < 1e-3 ? `${+(s * 1e6).toFixed(1)} µs` : a < 1 ? `${+(s * 1e3).toFixed(4)} ms` : `${+s.toFixed(4)} s`;
}
export const hzText = (hz: number) => (hz >= 1e6 ? `${r3(hz / 1e6)} MHz` : hz >= 1e3 ? `${r3(hz / 1e3)} kHz` : `${r3(hz)} Hz`);
/** "High 520 µs", with period and frequency when the level comes back in sight. */
export function pulseText(p: Pulse): string {
  const w = p.high ? 'High' : 'Low';
  if (p.a === null || p.b === null) return w;
  const len = `${w} ${gapText((p.b - p.a) / LOGIC_SPS)}`;
  if (p.c === null) return len;
  const T = (p.c - p.a) / LOGIC_SPS;
  return `${len}, period ${gapText(T)}, ${hzText(1 / T)}`;
}
/** Whether none of the lines in `mask` changes in what is shown. False when a line is not known. */
export function still(v: Cols, mask: number): boolean {
  let hi = 0, lo = 0, n = 0;
  for (let c = 0; c < v.high.length; c++) { if (v.flag[c]) continue; if ((v.high[c] | v.low[c]) & mask) n++; hi |= v.high[c]; lo |= v.low[c]; }
  return n > v.high.length / 2 && !(hi & lo & mask) && !(mask & ~(hi | lo));
}

/* ---------- messages as rows ---------- */
export interface MsgRow { t0: number; t1: number; lane: number; /** The first column. */ main: string; /** The second: hex of a UART line, text of the bytes of the others. */ side: string; err: string }
const dataOf = (b: Float64Array, lane?: number) => { const o: number[] = []; for (let i = 0; i < b.length; i += 6) if (b[i + 2] === K.Data && (lane === undefined || b[i + 3] === lane)) o.push(b[i + 4]); return o; };
/** The bytes as text, when most of them are. */
export const readable = (b: number[]) => { const n = b.filter(x => x > 31 && x < 127).length; return n > 1 && n >= b.length / 2 ? asText(b) : ''; };
/** One row for a UART line or an I2C transfer, two for an SPI transfer. */
export function msgRows(m: BusMsg[]): MsgRow[] {
  const o: MsgRow[] = [];
  for (const q of m) {
    const b = q.b ?? new Float64Array(0), at = { t0: q.t0, t1: q.t1, err: q.err };
    if (q.bus === 'SPI') { for (const l of [0, 1]) { const x = dataOf(b, l); if (x.length) o.push({ ...at, lane: l, main: spaced(x), side: readable(x) }); } continue; }
    if (q.bus === 'I2C') { o.push({ ...at, lane: 0, main: q.text, side: readable(dataOf(b)) }); continue; }
    const x = dataOf(b); let end = x.length;
    if (x[end - 1] === 10) end--; if (x[end - 1] === 13) end--;
    o.push({ ...at, lane: q.lane, main: x.length ? plainText(x.slice(0, end)) || 'Empty line' : q.text, side: spaced(x) });
  }
  return o;
}
/** Items with a fault in them. */
export function errCount(a: ArrayLike<number>): number { let n = 0; for (let i = 5; i < a.length; i += 6) if (a[i] & ERR_BITS) n++; return n; }
/** "8N1", "mode 0, MSB first": the settings that are seldom changed, in short. */
export function shortSet(d: DecSet): string {
  return d.proto === 'UART' ? `${d.uart.bits}${d.uart.parity}${d.uart.stop}${d.uart.inv ? ', idle low' : ''}` : d.proto === 'SPI' ? `Mode ${d.spi.mode}, ${d.spi.order}${d.spi.act === 'HIGH' ? ', CS high' : ''}` : '';
}
