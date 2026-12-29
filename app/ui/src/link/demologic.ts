// Demo unit: the digital port D0 to D7 as docs/LOGIC-FIRMWARE-SPEC.md asks for it, with things wired to it. UART: TX
// goes back to RX. I2C: a temperature sensor at 0x48, an EEPROM of 256 bytes at 0x50. SPI: a flash chip. While
// listening, a made-up target talks on the chosen bus at each peak of the demo current (demo.ts `cur`).
import { argList, parseBool, parseNum } from '../state/scpi.ts';

const SPS = 400_000, CLOCK = 100e6;
export type Bus = 'OFF' | 'SPI' | 'I2C' | 'UART';
const BUSES: Bus[] = ['OFF', 'SPI', 'I2C', 'UART'];
const PINS: Record<Bus, number> = { OFF: 0, SPI: 0x0f, I2C: 0x30, UART: 0xc0 };
const text = (s: string) => [...new TextEncoder().encode(s)];
const toHex = (b: ArrayLike<number>) => Array.from(b, x => x.toString(16).padStart(2, '0')).join('').toUpperCase();
const mirror = (b: number) => { let r = 0; for (let i = 0; i < 8; i++) if (b >> i & 1) r |= 128 >> i; return r; };

/** Levels of the eight lines as changes at sample numbers. */
class Wave {
  at: number[] = []; lv: number[] = [];
  t = 0; now: number;
  constructor(rest: number) { this.now = rest; this.at.push(-1); this.lv.push(rest); }
  pin(p: number, high: boolean) { this.now = high ? this.now | 1 << p : this.now & ~(1 << p); this.at.push(this.t * SPS); this.lv.push(this.now); }
  uart(p: number, baud: number, bytes: number[]) {
    const bit = (v: boolean) => { this.pin(p, v); this.t += 1 / baud; };
    for (const b of bytes) { bit(false); for (let i = 0; i < 8; i++) bit(!!(b >> i & 1)); bit(true); }
  }
  /** `r`: read. Each byte with the acknowledge that follows it. */
  i2c(hz: number, parts: { addr: number; r: boolean; bytes: number[]; none?: boolean }[]) {
    const q = 0.25 / hz, d = 4, c = 5;
    const bit = (v: boolean) => { this.pin(d, v); this.t += q; this.pin(c, true); this.t += 2 * q; this.pin(c, false); this.t += q; };
    const byte = (v: number, ack: boolean) => { for (let i = 7; i >= 0; i--) bit(!!(v >> i & 1)); bit(!ack); };
    for (const m of parts) {
      this.pin(d, true); this.t += q; this.pin(c, true); this.t += 2 * q; this.pin(d, false); this.t += 2 * q; this.pin(c, false); this.t += q;
      byte(m.addr << 1 | +m.r, !m.none);
      if (!m.none) m.bytes.forEach((b, i) => byte(b, !m.r || i < m.bytes.length - 1));
    }
    this.pin(d, false); this.t += q; this.pin(c, true); this.t += 2 * q; this.pin(d, true); this.t += 4 * q;
  }
  spi(hz: number, out: number[], back: number[]) {
    const h = 0.5 / hz;
    this.pin(0, false); this.t += h;
    out.forEach((o, k) => { for (let i = 7; i >= 0; i--) { this.pin(3, !!(o >> i & 1)); this.pin(2, !!(back[k] >> i & 1)); this.t += h; this.pin(1, true); this.t += h; this.pin(1, false); } });
    this.t += h; this.pin(2, false); this.pin(3, false); this.pin(0, true); this.t += 2 * h;
  }
}

const temp = (sec: number) => { const v = Math.round((24.5 + 1.5 * Math.sin(sec / 20)) * 16) << 4; return [v >> 8, v & 255]; };

/** What the target says in second `sec`: at each wake-up every 250 ms, and during the radio burst at 0.62 s. */
export function targetWave(bus: Bus, sec: number): Wave {
  const w = new Wave(bus === 'SPI' ? 0x01 : bus === 'I2C' ? 0x30 : 0xc0);
  const wakes = [0.0203, 0.2703, 0.5203, 0.7703];
  const say = (t: number, i: number) => {
    w.t = t;
    if (bus === 'UART') w.uart(7, 19200, text(i === 3 ? 'sleep 10\n' : 'wake\n').slice(0, 9));
    else if (bus === 'I2C') w.i2c(100e3, [{ addr: 0x48, r: false, bytes: [0] }, { addr: 0x48, r: true, bytes: temp(sec) }]);
    else w.spi(100e3, [0x9f, 0, 0, 0], [0xff, 0xef, 0x40, 0x18]);
  };
  const radio = () => {
    w.t = 0.6202;
    const n = String(sec % 100).padStart(2, '0');
    if (bus === 'UART') { w.uart(7, 19200, text(`AT+SEND=${n}\n`)); w.t += 5e-4; w.uart(6, 19200, text('OK\n')); }
    else if (bus === 'I2C') {
      w.i2c(100e3, [{ addr: 0x50, r: false, bytes: [0x10, ...text(`log ${n}`)] }]);
      // The memory is busy writing: it does not answer at first.
      for (let k = 0; k < 3; k++) { w.t += 1e-3; w.i2c(100e3, [{ addr: 0x50, r: false, bytes: [], none: k < 2 }]); }
    } else {
      w.spi(100e3, [0x06], [0xff]); w.t += 2e-4;
      const b = [0x02, 0, 0x10, 0, ...text(`log ${n}`)];
      w.spi(100e3, b, b.map(() => 0xff));
      w.t += 1e-3; w.spi(100e3, [0x05, 0], [0xff, 0x00]);
    }
  };
  if (bus !== 'OFF') { say(wakes[0], 0); say(wakes[1], 1); say(wakes[2], 2); radio(); say(wakes[3], 3); }
  return w;
}

export class DemoLogic {
  private on = true; private dir = 0; private out = 0; private mode: Bus = 'OFF'; private listen: Bus = 'OFF';
  private spi = { hz: 1e6, mode: 0, order: 'MSB', cs: 'LOW' };
  private i2c = { hz: 100e3 };
  private uart = { baud: 115200, bits: 8, par: 'N', stop: 1 };
  private pulse = { line: -1, until: 0 };
  /** UART bytes on their way back, with the time each is in. */
  private rx: { at: number; b: number }[] = []; private lost = 0; private rxErr = 0;
  private reg = 0; private cfg = [0x60, 0xa0]; private lim = [[0x4b, 0], [0x50, 0]];
  private mem = new Uint8Array(256).fill(0xff); private ptr = 0;
  private flash: Uint8Array; private wel = false;
  private wave: { bus: Bus; sec: number; w: Wave; i: number } | null = null;
  private err: (code: number, msg: string) => Error;
  /** `bare`: no supply and nothing connected. */
  private bare: boolean;
  constructor(err: (code: number, msg: string) => Error, bare = false) {
    this.err = err; this.bare = bare;
    this.mem.set(text('PowerAnalyzer demo EEPROM'));
    this.flash = new Uint8Array(4096).fill(0xff); this.flash.set(text('PowerAnalyzer demo flash'));
  }
  /** Start, a fault, *RST, port off: every pin is an input. */
  reset() { this.dir = 0; this.out = 0; this.mode = 'OFF'; this.listen = 'OFF'; this.pulse.line = -1; this.rx = []; this.lost = this.rxErr = 0; }
  private range() { return this.err(-222, 'Data out of range.'); }
  private conflict(w: string) { return this.err(-221, `Settings conflict: ${w}.`); }
  private hw(w: string) { return this.err(-365, w); }
  private int(s: string | undefined, lo: number, hi: number): number {
    const v = s === undefined ? null : /^0x[0-9a-f]+$/i.test(s) ? parseInt(s, 16) : parseNum(s, lo, hi);
    if (v === null || !Number.isInteger(v) || v < lo || v > hi) throw this.range();
    return v;
  }
  private bytes(s: string | undefined, min = 1): number[] {
    const t = s ?? '';
    if (!/^(?:[0-9a-f]{2})*$/i.test(t) || t.length < 2 * min || t.length > 528) throw this.range();
    return (t.match(/../g) ?? []).map(x => parseInt(x, 16));
  }
  private pick<T extends string>(s: string | undefined, of: readonly T[]): T { const v = (s ?? '').toUpperCase() as T; if (!of.includes(v)) throw this.range(); return v; }
  private count(a: string[], n: number) { if (a.length !== n) throw this.range(); }
  private bus(b: Bus) { if (!this.on) throw this.hw('Port is off'); if (this.mode !== b) throw this.conflict(`mode is not ${b}`); }
  /** Pins the mode or the listening uses. Without CS from the bus D0 stays free. */
  private used() { return this.mode === 'SPI' && this.spi.cs === 'NONE' ? 0x0e : PINS[this.mode] | PINS[this.listen]; }

  level(now = performance.now()): number {
    if (!this.on || this.bare) return 0;
    const s = now / 1000;
    if (this.listen !== 'OFF') return this.at(this.listen, s * SPS) & PINS[this.listen] | 0xf1 & ~PINS[this.listen];
    let v = 0x31 | ((s % 1) < 0.5 ? 0x08 : 0), out = this.out;
    if (this.mode === 'SPI') v = v & 0xf0 | (this.spi.cs === 'HIGH' ? 0 : 1) | (this.spi.mode & 2);
    if (this.pulse.line >= 0) { if (now < this.pulse.until) out ^= 1 << this.pulse.line; else this.pulse.line = -1; }
    v = v & ~this.dir | out & this.dir;
    // D6 and D7 are one wire.
    const wire = this.mode === 'UART' ? 0xc0 : (this.dir >> 6 & 1) ? (v & 0x40 ? 0xc0 : 0) : (this.dir >> 7 & 1) ? (v & 0x80 ? 0xc0 : 0) : 0xc0;
    return v & 0x3f | wire;
  }
  private at(bus: Bus, k: number): number {
    const w = targetWave(bus, Math.floor(k / SPS)), x = k % SPS;
    let i = 0; while (i + 1 < w.at.length && w.at[i + 1] <= x) i++;
    return w.lv[i];
  }

  get mask() { return this.on ? PINS[this.listen] : 0; }
  /** The logic bytes of `n` samples from `from` on, undefined while not listening. */
  sample(from: number, n: number): Uint8Array | undefined {
    const bus = this.listen; if (!this.mask) return undefined;
    const o = new Uint8Array(n); if (this.bare) return o;
    for (let k = 0; k < n;) {
      const sec = Math.floor((from + k) / SPS), base = sec * SPS;
      let q = this.wave;
      if (!q || q.bus !== bus || q.sec !== sec) q = this.wave = { bus, sec, w: targetWave(bus, sec), i: 0 };
      const { at, lv } = q.w, end = Math.min(n, base + SPS - from);
      while (q.i + 1 < at.length && at[q.i + 1] <= from + k - base) q.i++;
      const next = q.i + 1 < at.length ? Math.min(end, Math.ceil(at[q.i + 1]) + base - from) : end;
      o.fill(lv[q.i] & PINS[bus], k, next); k = next;
    }
    return o;
  }

  query(key: string, args: string): string {
    const a = argList(args);
    switch (key) {
      case 'DIG:ENAB': return this.on ? '1' : '0';
      case 'DIG:STAT': case 'DIG:LEV': return String(this.level());
      case 'DIG:DIR': return String(this.dir);
      case 'DIG:OUTP': return String(this.out);
      case 'DIG:MODE': return this.mode;
      case 'DIG:LIST': return this.listen;
      case 'DIG:SPI:CONF': return `${Math.round(this.spi.hz)},${this.spi.mode},${this.spi.order},${this.spi.cs}`;
      case 'DIG:I2C:CONF': return String(Math.round(this.i2c.hz));
      case 'DIG:UART:CONF': return `${Math.round(this.uart.baud)},${this.uart.bits},${this.uart.par},${this.uart.stop}`;
      case 'DIG:SPI:TRAN': { this.count(a, 1); const b = this.bytes(a[0]); this.bus('SPI'); return toHex(this.transfer(b)); }
      case 'DIG:I2C:FREE': return '0';
      case 'DIG:I2C:SCAN': this.bus('I2C'); return '72,80';
      case 'DIG:I2C:READ': { this.count(a, 2); const ad = this.int(a[0], 0, 127), n = this.int(a[1], 1, 264); this.bus('I2C'); return toHex(this.read(ad, n)); }
      case 'DIG:I2C:WRRD': {
        this.count(a, 3); const ad = this.int(a[0], 0, 127), n = this.int(a[1], 1, 264), b = this.bytes(a[2]);
        this.bus('I2C'); this.write(ad, b); return toHex(this.read(ad, n));
      }
      case 'DIG:UART:READ': {
        this.bus('UART');
        const now = performance.now(), here = this.rx.filter(x => x.at <= now); this.rx = this.rx.filter(x => x.at > now);
        const lost = this.lost + Math.max(0, here.length - 256), r = `${lost},${this.rxErr},${toHex(here.slice(-256).map(x => x.b))}`;
        this.lost = this.rxErr = 0;
        return r;
      }
      default: throw this.err(-113, 'Undefined header.');
    }
  }

  set(key: string, a: string[]) {
    switch (key) {
      case 'DIG:ENAB': { this.count(a, 1); const v = parseBool(a[0]); if (v === null) throw this.range(); this.on = v; if (!v) this.reset(); return; }
      case 'DIG:DIR': {
        this.count(a, 1); const m = this.int(a[0], 0, 255);
        if (m && !this.on) throw this.hw('Port is off');
        if (m & this.used()) throw this.conflict('the bus uses this pin');
        this.dir = m; return;
      }
      case 'DIG:OUTP': { this.count(a, 2); const m = this.int(a[0], 0, 255), v = this.int(a[1], 0, 255); this.out = this.out & ~m | v & m; return; }
      case 'DIG:PULS': {
        this.count(a, 2); const l = this.int(a[0], 0, 7), us = this.int(a[1], 1, 1e6);
        if (!this.on) throw this.hw('Port is off');
        if (!(this.dir >> l & 1)) throw this.conflict(`D${l} is an input`);
        this.pulse = { line: l, until: performance.now() + us / 1000 }; return;
      }
      case 'DIG:MODE': case 'DIG:LIST': {
        this.count(a, 1); const b = this.pick(a[0], BUSES);
        if (b !== 'OFF' && !this.on) throw this.hw('Port is off');
        this.mode = key === 'DIG:MODE' ? b : 'OFF'; this.listen = key === 'DIG:LIST' ? b : 'OFF';
        this.dir &= ~this.used(); this.rx = []; this.lost = this.rxErr = 0; return;
      }
      case 'DIG:SPI:CONF': {
        this.count(a, 4); const hz = this.int(a[0], 1000, 50e6), mode = this.int(a[1], 0, 3), order = this.pick(a[2], ['MSB', 'LSB']), cs = this.pick(a[3], ['LOW', 'HIGH', 'NONE']);
        this.spi = { hz: CLOCK / (2 * Math.ceil(CLOCK / 2 / hz)), mode, order, cs }; if (this.mode === 'SPI') this.dir &= ~this.used(); return;
      }
      case 'DIG:I2C:CONF': this.count(a, 1); this.i2c.hz = CLOCK / Math.ceil(CLOCK / this.int(a[0], 10e3, 1e6)); return;
      case 'DIG:UART:CONF': {
        this.count(a, 4); const baud = this.int(a[0], 300, 12.5e6), bits = this.int(a[1], 7, 8), par = this.pick(a[2], ['N', 'E', 'O']), stop = this.int(a[3], 1, 2);
        this.uart = { baud: CLOCK / Math.round(CLOCK / baud), bits, par, stop }; return;
      }
      case 'DIG:I2C:FREE': this.bus('I2C'); return;
      case 'DIG:I2C:WRIT': { this.count(a, 2); const ad = this.int(a[0], 0, 127), b = this.bytes(a[1]); this.bus('I2C'); this.write(ad, b); return; }
      case 'DIG:UART:WRIT': {
        this.count(a, 1); const b = this.bytes(a[0]); this.bus('UART');
        const u = this.uart, ms = (1 + u.bits + +(u.par !== 'N') + u.stop) / u.baud * 1000;
        let t = Math.max(performance.now(), this.rx[this.rx.length - 1]?.at ?? 0);
        for (const x of b) this.rx.push({ at: t += ms, b: u.bits === 7 ? x & 127 : x });
        return;
      }
      default: throw this.err(-113, 'Undefined header.');
    }
  }

  private write(ad: number, b: number[]) {
    if (ad === 0x48) { this.reg = b[0] & 3; if (b.length > 2) { if (this.reg === 1) this.cfg = b.slice(1, 3); else if (this.reg > 1) this.lim[this.reg - 2] = b.slice(1, 3); } return; }
    // A page of 8 bytes: writing past its end goes on at its start.
    if (ad === 0x50) { this.ptr = b[0]; b.slice(1).forEach(x => { this.mem[this.ptr] = x; this.ptr = this.ptr & 0xf8 | (this.ptr + 1) & 7; }); return; }
    throw this.hw(`No answer from 0x${toHex([ad])}`);
  }
  private read(ad: number, n: number): number[] {
    if (ad === 0x48) { const r = this.reg === 0 ? temp(performance.now() / 1000) : this.reg === 1 ? this.cfg : this.lim[this.reg - 2]; return Array.from({ length: n }, (_, i) => r[i] ?? 0xff); }
    if (ad === 0x50) return Array.from({ length: n }, () => { const v = this.mem[this.ptr]; this.ptr = (this.ptr + 1) & 255; return v; });
    throw this.hw(`No answer from 0x${toHex([ad])}`);
  }
  /** The flash chip: modes 0 and 3, MSB first, CS low. */
  private transfer(b: number[]): number[] {
    const s = this.spi, sel = s.cs === 'LOW' || (s.cs === 'NONE' && !!(this.dir & 1) && !(this.out & 1));
    if (!sel) return b.map(() => 0xff);
    const turn = s.order === 'LSB' ? b.map(mirror) : b, r = this.chip(s.mode === 1 || s.mode === 2 ? turn.map((x, i) => (turn[i - 1] ?? 0) << 7 & 255 | x >> 1) : turn);
    return s.order === 'LSB' ? r.map(mirror) : r;
  }
  private chip(b: number[]): number[] {
    const r = b.map(() => 0xff), ad = (b[1] << 16 | b[2] << 8 | b[3]) & 4095;
    const give = (from: number, f: (i: number) => number) => { for (let i = from; i < b.length; i++) r[i] = f(i - from); };
    switch (b[0]) {
      case 0x9f: give(1, i => [0xef, 0x40, 0x18][i % 3]); break;
      case 0x90: give(4, i => (i & 1 ? 0x17 : 0xef)); break;
      case 0xab: give(4, () => 0x17); break;
      case 0x05: give(1, () => (this.wel ? 2 : 0)); break;
      case 0x06: this.wel = true; break;
      case 0x04: this.wel = false; break;
      case 0x03: give(4, i => this.flash[(ad + i) & 4095]); break;
      // Programming only clears bits, inside a page of 256 bytes.
      case 0x02: if (this.wel) { b.slice(4).forEach((x, i) => { this.flash[ad & 0xf00 | (ad + i) & 255] &= x; }); this.wel = false; } break;
      case 0x20: if (this.wel) { this.flash.fill(0xff); this.wel = false; } break;
    }
    return r;
  }
}
