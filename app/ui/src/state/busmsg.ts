// Decoded items as messages for the Log tab: a UART line, an I2C transfer from start to stop, an SPI transfer while CS is
// active. The same for all three: when it began, on which current sample, what was said, what was wrong. Pure.
import { K, ERR_BITS, LOGIC_SPS, errText, hex2, itemText, type Proto } from './logicmath.ts';

/** `t0`: the first current sample at which the lines show the message. `t1`: its end. In samples. */
export interface BusMsg { t0: number; t1: number; bus: Proto; lane: number; text: string; err: string; /** More of it may come. */ open: boolean; /** Start of its last item. */ z: number; /** Its items, six numbers each. Only the newest messages keep them. */ b?: Float64Array }
/** Items in one message. A longer one goes on in the next. */
export const MSG_MAX = 256;
const N_FIRST = 128;
/** Finished messages that keep their bytes for the plot. */
const ITEMS_KEPT = 3000;
/** A UART line without a line end is over after this pause: 20 ms, or four bytes when they are longer. */
const PAUSE = 0.02 * LOGIC_SPS;

/** The current sample an item belongs to: the first one taken with the line already changed. */
export const sampleOf = (t: number) => Math.ceil(t - 1e-6);

/** UTF-8 where it is valid, \xNN for everything else that does not print. */
export function plainText(b: number[]): string {
  let s = '';
  for (let i = 0; i < b.length;) {
    const n = b[i] >= 0xf0 ? 4 : b[i] >= 0xe0 ? 3 : b[i] >= 0xc2 ? 2 : 1;
    if (n > 1) try { s += new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(Uint8Array.from(b.slice(i, i + n))); i += n; continue; } catch { /* not UTF-8 */ }
    s += b[i] > 31 && b[i] < 127 ? String.fromCharCode(b[i]) : b[i] === 9 ? '\t' : `\\x${hex2(b[i])}`; i++;
  }
  return s;
}

interface Open { it: number[][] }
const laneOf = (bus: Proto, lane: number) => (bus === 'UART' ? lane : 0);

function make(bus: Proto, it: number[][], hex: boolean, open: boolean): BusMsg {
  const errs = [...new Set(it.map(x => errText(x[2], x[5] & ERR_BITS)).filter(Boolean))].join(', '), lane = laneOf(bus, it[0][3]);
  let text: string;
  const what = (x: number[]) => (x[2] === K.Data ? hex2(x[4]) : itemText(x[2], x[4], 'hex'));
  if (bus === 'UART') {
    let b = it;
    if (!hex) { if (b[b.length - 1][2] === K.Data && b[b.length - 1][4] === 10) b = b.slice(0, -1); if (b.length && b[b.length - 1][2] === K.Data && b[b.length - 1][4] === 13) b = b.slice(0, -1); }
    text = '';
    for (let i = 0; i < b.length;) {
      let j = i; while (j < b.length && b[j][2] === K.Data) j++;
      if (j > i) { text += hex ? `${text && ' '}${b.slice(i, j).map(what).join(' ')}` : plainText(b.slice(i, j).map(x => x[4])); i = j; } else { text += `${text && ' '}${what(b[i])} `; i++; }
    }
    text = text.trimEnd() || (hex ? '' : 'Empty line');
  } else if (bus === 'I2C') {
    // The addresses say where a repeated start was.
    text = it.filter(x => x[2] !== K.Start && x[2] !== K.Stop && x[2] !== K.Restart).map((x, i) => (i && (x[2] === K.AddrW || x[2] === K.AddrR) ? `, ${what(x)}` : ` ${what(x)}`)).join('').trim() || 'No address';
  } else {
    text = [0, 1].map(l => { const b = it.filter(x => x[3] === l); return b.length ? `${l ? 'MISO' : 'MOSI'} ${b.map(what).join(' ')}` : ''; }).filter(Boolean).join('  ');
  }
  return { t0: sampleOf(it[0][0]), t1: Math.max(...it.map(x => x[1])), bus, lane, text, err: errs, open, z: sampleOf(it[it.length - 1][0]), b: Float64Array.from(it.flat()) };
}

/** Messages of decoded items, six numbers each, in order of time. `last`: samples decoded up to here. `from`: per lane, items
 *  that began before are left out. */
export function messages(bus: Proto, a: Float64Array, last: number, hex: boolean, from: [number, number] = [-Infinity, -Infinity]): BusMsg[] {
  const out: BusMsg[] = [], on: (Open | null)[] = [null, null];
  const close = (l: number, open = false) => { const o = on[l]; if (o) out.push(make(bus, o.it, hex, open)); on[l] = null; };
  const over = (o: Open, t: number) => { const x = o.it[o.it.length - 1]; return bus === 'UART' && t - x[1] > Math.max(PAUSE, 4 * (x[1] - x[0])); };
  for (let i = 0; i < a.length; i += 6) {
    const x = [a[i], a[i + 1], a[i + 2], a[i + 3], a[i + 4], a[i + 5]], l = laneOf(bus, x[3]);
    if (sampleOf(x[0]) < from[l]) continue;
    const o = on[l], prev = o?.it[o.it.length - 1];
    if (o && prev) {
      if (over(o, x[0]) || (o.it.length >= MSG_MAX && x[0] !== prev[0])
        || (bus === 'UART' && prev[4] === 13 && prev[2] === K.Data && !(x[2] === K.Data && x[4] === 10))
        || (bus === 'I2C' && x[2] === K.Start)
        // Both data lines of one byte start together.
        || (bus === 'SPI' && x[5] & N_FIRST && x[0] !== prev[0])) close(l);
    }
    (on[l] ??= { it: [] }).it.push(x);
    if ((bus === 'UART' && x[2] === K.Data && x[4] === 10) || (bus === 'I2C' && x[2] === K.Stop)) close(l);
  }
  for (const l of [0, 1]) { const o = on[l]; if (o) close(l, !over(o, last)); }
  return out.sort((p, q) => p.t0 - q.t0);
}

/** Messages of the live stream. Those that can still change are made again at each look, the others stay. */
export class LiveMsgs {
  done: BusMsg[] = []; tail: BusMsg[] = []; private bare = 0; private hex: boolean | null = null; private from: [number, number] = [0, 0];
  /** Messages kept, and how many older ones went. */
  gone = 0;
  readonly max: number;
  constructor(max: number) { this.max = max; }
  /** The items are wanted from here on. */
  get since() { return Math.min(...this.from); }
  /** Decode again from sample `t`: what was read after it goes. */
  redo(t: number) { this.done = this.done.filter(m => m.t0 < t); this.tail = []; this.from = [t, t]; }
  /** Another bus from sample `t` on: what was read stays. */
  next(t: number) { this.done.push(...this.tail.map(m => ({ ...m, open: false }))); this.tail = []; this.from = [t, t]; }
  take(bus: Proto, items: Float64Array, last: number, hex: boolean) {
    const all = messages(bus, items, last, hex, this.from), sure = last - LOGIC_SPS, from: [number, number] = [...this.from];
    this.tail = [];
    // Text or Hex was changed: the finished ones too, as far back as their bytes are kept.
    if (this.hex !== null && this.hex !== hex) this.done = this.done.map(m => (m.b ? { ...m, text: make(m.bus, Array.from({ length: m.b.length / 6 }, (_, i) => [...m.b!.subarray(i * 6, i * 6 + 6)]), hex, m.open).text } : m));
    this.hex = hex;
    for (const l of [0, 1]) {
      const of = all.filter(m => m.lane === l), k = of.findIndex(m => m.t1 >= sure || (m.open && bus === 'I2C')), n = k < 0 ? of.length : k;
      this.done.push(...of.slice(0, n)); this.tail.push(...of.slice(n));
      from[l] = n < of.length ? of[n].t0 : Math.max(from[l], sure, n ? of[n - 1].z + 1 : 0);
    }
    this.from = from;
    this.done.sort((p, q) => p.t0 - q.t0); this.tail.sort((p, q) => p.t0 - q.t0);
    for (; this.bare < this.done.length - ITEMS_KEPT; this.bare++) delete this.done[this.bare].b;
    if (this.done.length > this.max) this.bare = Math.max(0, this.bare - (this.done.length - this.max));
    if (this.done.length > this.max) this.gone += this.done.splice(0, this.done.length - this.max).length;
  }
  get all() { return [...this.done, ...this.tail].sort((p, q) => p.t0 - q.t0); }
}
