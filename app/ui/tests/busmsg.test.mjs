// The bus lines of the Log tab: made-up UART, I2C and SPI traffic at known current samples, through stream bytes, the
// engine and busmsg.ts. Expected texts and places are written out by hand.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { runJob } from '../src/engine/lab/core.ts';
import { encodeFrame } from '../src/link/pas1.ts';
import * as L from '../src/state/logicmath.ts';
import { LiveMsgs, MSG_MAX, messages, plainText, sampleOf } from '../src/state/busmsg.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), skip = !existsSync(pkg + 'pa_wasm.js') && 'wasm pkg not built';
let mod;
async function engine() {
  if (!mod) { mod = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); mod.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') }); }
  return mod;
}
const SPS = 400_000, MASK = { UART: 0xc0, I2C: 0x30, SPI: 0x0f }, REST = { UART: 0xc0, I2C: 0x30, SPI: 0x01 };

/** Levels, one byte a sample, changed at whole samples. */
class Lines {
  constructor(bus, n) { this.n = n; this.rest = REST[bus]; this.c = []; }
  set(at, pin, high) { this.c.push([at, pin, high]); }
  get b() {
    const o = new Uint8Array(this.n); let v = this.rest, t = 0;
    for (const [at, pin, high] of this.c.toSorted((p, q) => p[0] - q[0])) { o.fill(v, t, at); t = at; v = high ? v | 1 << pin : v & ~(1 << pin); }
    return o.fill(v, t);
  }
  /** 20 samples a bit: 20,000 baud. */
  uart(at, pin, s) { for (const c of new TextEncoder().encode(s)) { this.set(at, pin, false); for (let i = 0; i < 8; i++) this.set(at + 20 * (i + 1), pin, !!(c >> i & 1)); this.set(at + 180, pin, true); at += 200; } return at; }
  /** 40 samples a clock. `parts`: [address, read, bytes, answered]. */
  i2c(at, parts) {
    let t = at;
    parts.forEach(([a, r, bytes, ok = true], k) => {
      if (k) { this.set(t + 5, 4, true); this.set(t + 10, 5, true); t += 20; }
      this.set(t, 4, false); this.set(t + 10, 5, false); t += 10;
      [a << 1 | r, ...bytes].forEach((v, j) => { for (let i = 0; i < 9; i++) { this.set(t + 10, 4, i < 8 ? !!(v >> (7 - i) & 1) : j ? !!r && j === bytes.length : !ok); this.set(t + 20, 5, true); this.set(t + 40, 5, false); t += 40; } });
    });
    this.set(t + 10, 4, false); this.set(t + 20, 5, true); this.set(t + 40, 4, true); return t + 40;
  }
  /** Mode 0, 20 samples a clock. The first bit is on the line at `at`. */
  spi(at, out, back) {
    this.set(at - 10, 0, false);
    out.forEach((o, k) => { for (let i = 0; i < 8; i++) { const t = at + (k * 8 + i) * 20; this.set(t, 3, !!(o >> (7 - i) & 1)); this.set(t, 2, !!(back[k] >> (7 - i) & 1)); this.set(t + 10, 1, true); this.set(t + 20, 1, false); } });
    this.set(at + out.length * 160 + 10, 0, true);
  }
}
const frames = (bus, b) => { const o = []; for (let k = 0; k < b.length; k += 1000) { const f = new Uint8Array(2000).map((_, i) => (i % 2 ? 3 : 0)); o.push(encodeFrame({ seq: k / 1000, logicMask: MASK[bus] }, new Uint16Array(2000).fill(9000), f, b.subarray(k, k + 1000))); } return o; };
const set = (bus, x = {}) => ({ ...L.DEC_DEF, proto: bus, uart: { ...L.DEC_DEF.uart, baud: 20_000 }, ...x });
let keys = 0;
const run = async (bus, parts, at = 0, key = `b${++keys}`, x = {}) => (await runJob(await engine(), { what: 'logic', of: key, dec: L.decCode(set(bus)), list: 1e5, ahead: 0, dt: 1 / SPS, lo: 0, hi: 1e12, src: { kind: 'stream', parts, at, hold: false }, ...x }, async () => {})).logic;
const whole = async (bus, b, hex = false) => { const o = await run(bus, frames(bus, b)); return messages(bus, o.list.items, o.last, hex); };
const brief = m => m.map(x => [x.t0, x.lane, x.text, x.err]);

test('UART: a line starts at the sample of its first start bit', { skip }, async () => {
  const l = new Lines('UART', 100_000);
  l.uart(5003, 7, 'Device booted\r\n'); l.uart(5100, 6, 'AT\r'); l.uart(20_001, 7, 'T 21.3 °C\n\n'); l.uart(40_000, 7, 'no end'); l.uart(60_007, 7, 'next\n');
  assert.deepEqual(brief(await whole('UART', l.b)), [[5003, 1, 'Device booted', ''], [5100, 0, 'AT', ''], [20_001, 1, 'T 21.3 °C', ''], [22_201, 1, 'Empty line', ''], [40_000, 1, 'no end', ''], [60_007, 1, 'next', '']]);
  assert.equal((await whole('UART', l.b, true))[1].text, '41 54 0D');
});
test('I2C: a transfer starts at the sample of its start condition', { skip }, async () => {
  const l = new Lines('I2C', 60_000);
  l.i2c(3001, [[0x48, 0, [0x00]], [0x48, 1, [0x18, 0x80]]]); l.i2c(20_002, [[0x50, 0, [], false]]); l.i2c(30_777, [[0x50, 0, [0x10, 0xaf]]]);
  assert.deepEqual(brief(await whole('I2C', l.b)), [[3001, 0, '48 write 00, 48 read 18 80', ''], [20_002, 0, '50 write', 'No answer'], [30_777, 0, '50 write 10 AF', '']]);
});
test('SPI: a transfer is what CS holds together, from the sample of its first bit', { skip }, async () => {
  const l = new Lines('SPI', 40_000);
  l.spi(4001, [0x9f, 0, 0, 0], [0xff, 0xef, 0x40, 0x18]); l.spi(4001 + 640 + 40, [0x06], [0xff]); l.spi(20_002, [0x05, 0], [0xff, 0x02]);
  assert.deepEqual(brief(await whole('SPI', l.b)), [[4001, 0, 'MOSI 9F 00 00 00  MISO FF EF 40 18', ''], [4681, 0, 'MOSI 06  MISO FF', ''], [20_002, 0, 'MOSI 05 00  MISO FF 02', '']]);
});
test('errors are said, nothing is left out', { skip }, async () => {
  const l = new Lines('UART', 30_000); l.uart(3000, 7, 'ab\n'); l.set(3000 + 200 + 180, 7, false); l.set(3000 + 200 + 200, 7, true); l.uart(14_000, 7, 'ok\n');
  const m = await whole('UART', l.b); assert.ok(m.some(x => x.err.includes('Framing') && x.t0 === 3000)); assert.equal(m.at(-1).text, 'ok');
  assert.equal(plainText([0x61, 0, 0xc3, 0xa9, 0xff, 9, 0x62]), 'a\\x00é\\xFF\tb');
  // A long run without an end goes on in the next message.
  const it = new Float64Array(6 * 600); for (let i = 0; i < 600; i++) it.set([i * 200 - 0.5, i * 200 + 199.5, L.K.Data, 1, 65, 0], i * 6);
  const long = messages('UART', it, 200_000, false); assert.deepEqual(long.map(x => x.text.length), [MSG_MAX, MSG_MAX, 600 - 2 * MSG_MAX]); assert.equal(long[1].t0, MSG_MAX * 200);
  assert.equal(sampleOf(4000), 4000); assert.equal(sampleOf(3999.5), 4000);
});
test('live: the lines are the same as in one look, whatever the lots', { skip }, async () => {
  const N = 1_200_000;
  for (const bus of ['UART', 'I2C', 'SPI']) {
    const l = new Lines(bus, N);
    for (let t = 5000, k = 0; t < N - 20_000; t += 28_001, k++) {
      if (bus === 'UART') { l.uart(t, 7, `line ${k}, longer than its pause ${'x'.repeat(k % 60)}\n`); l.uart(t + 333, 6, k % 3 ? 'OK\n' : 'no end'); }
      else if (bus === 'I2C') l.i2c(t, [[0x48, 0, [k]], [0x48, 1, [k, 1, 2]]]); else l.spi(t, [k, 1, 2], [3, k, 4]);
    }
    const f = frames(bus, l.b), want = brief(await whole(bus, l.b)), key = `live${bus}`, log = new LiveMsgs(20_000); let seen = 0;
    for (let i = 0; i < f.length; i += 187) {
      const a = Math.max(0, i - 12), o = await run(bus, f.slice(a, i + 187).map(x => x.slice()), a * 1000, key, { since: log.since, keep: 2 * SPS });
      log.take(bus, o.list.items, o.last, false); seen = Math.max(seen, o.list.total);
    }
    // The last second may still change: a UART line without an end is open until its pause is over.
    assert.deepEqual(brief(log.all), want, bus); assert.ok(want.length >= 42, `${want.length}`); assert.ok(log.done.length > 20 && seen > 0);
  }
});
test('live: other settings read again what is held, another bus leaves the lines', () => {
  const log = new LiveMsgs(3), one = t => Float64Array.from([t, t + 200, L.K.Data, 1, 10, 0]);
  log.take('UART', one(1000), 1_000_000, false); log.take('UART', one(2_000_000), 3_000_000, false); assert.deepEqual(log.all.map(m => m.t0), [1000, 2_000_000]);
  log.redo(1_500_000); assert.deepEqual(log.all.map(m => m.t0), [1000]);
  log.next(3_000_000); log.take('SPI', one(2_500_000), 4_000_000, false); assert.equal(log.all.length, 1);
  for (const t of [4e6, 5e6, 6e6]) log.take('UART', one(t), t + 1e6, false);
  assert.equal(log.done.length, 3); assert.equal(log.gone, 1);
});

test('the lines of the live log follow Text and Hex, the finished ones too', () => {
  const log = new LiveMsgs(20_000), it = (t, v) => [t, t + 35, L.K.Data, 0, v, 0];
  log.take('UART', Float64Array.from([...it(1000, 79), ...it(1040, 75), ...it(1080, 10)]), 1_000_000, false);
  assert.deepEqual(log.all.map(m => m.text), ['OK']);
  log.take('UART', new Float64Array(0), 2_000_000, true);
  assert.deepEqual(log.all.map(m => m.text), ['4F 4B 0A']);
  log.take('UART', new Float64Array(0), 3_000_000, false);
  assert.deepEqual(log.all.map(m => m.text), ['OK']);
});
