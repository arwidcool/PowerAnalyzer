// The logic port: hex entry, commands, short console forms, the demo unit against docs/LOGIC-FIRMWARE-SPEC.md, and the
// logic lab over stream bytes, recordings and crops. Expected values are written out by hand.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { runJob } from '../src/engine/lab/core.ts';
import { encodeFrame } from '../src/link/pas1.ts';
import { demoLink } from '../src/link/demo.ts';
import { DemoLogic } from '../src/link/demologic.ts';
import { cropBytes } from '../src/state/cropmath.ts';
import { viewRefusal, readRefusal } from '../src/state/viewonly.ts';
import * as L from '../src/state/logicmath.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), skip = !existsSync(pkg + 'pa_wasm.js') && 'wasm pkg not built';
let mod;
async function engine() {
  if (!mod) { mod = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); mod.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') }); }
  return mod;
}
const SPS = 400_000, rest = async () => {};
const sleep = ms => new Promise(r => setTimeout(r, ms));

test('hex and text entry', () => {
  for (const s of ['9F 00 01', '9f0001', '0x9F, 0x00,0x01', '9Fh;0;1']) assert.deepEqual(L.parseHex(s), [0x9f, 0, 1], s);
  for (const s of ['', '  ', '9G', '123', '0x']) assert.throws(() => L.parseHex(s), L.EntryError, s);
  assert.deepEqual(L.parseText('a\\n\\x00\\\\é'), [97, 10, 0, 92, 0xc3, 0xa9]);
  assert.throws(() => L.parseText('\\q'), L.EntryError);
  assert.equal(L.parseAddr('0x3c'), 60); assert.equal(L.parseAddr('3C'), 60);
  for (const s of ['80', '', 'zz', '123']) assert.throws(() => L.parseAddr(s), L.EntryError);
  assert.deepEqual(L.readUart('0,2,48690A'), { lost: 0, bad: 2, bytes: [72, 105, 10] });
  assert.deepEqual(L.readUart('3,0,'), { lost: 3, bad: 0, bytes: [] });
  assert.throws(() => L.readUart('x')); assert.throws(() => L.readUart('0,0,ABC'));
  assert.deepEqual(L.readScan('72,80'), [72, 80]); assert.deepEqual(L.readScan('0x48,0x50'), [72, 80]); assert.deepEqual(L.readScan('NONE'), []); assert.throws(() => L.readScan('72,,80'));
});
test('short console forms', () => {
  const f = s => L.shortForm(s);
  assert.deepEqual(f('uart hello'), { bus: 'UART', lines: ['DIG:UART:WRIT 68656C6C6F'], ans: 'none' });
  assert.deepEqual(f('UART  a b\\n'), { bus: 'UART', lines: ['DIG:UART:WRIT 6120620A'], ans: 'none' });
  assert.equal(f('uart ' + 'x'.repeat(300)).lines.length, 2);
  assert.deepEqual(f('i2c scan'), { bus: 'I2C', lines: ['DIG:I2C:SCAN?'], ans: 'scan' });
  assert.deepEqual(f('i2c 3C w 00 AF').lines, ['DIG:I2C:WRIT 60,00AF']);
  assert.deepEqual(f('i2c 3C r 2').lines, ['DIG:I2C:READ? 60,2']);
  assert.deepEqual(f('i2c 3C wr 2 00').lines, ['DIG:I2C:WRRD? 60,2,00']);
  assert.deepEqual(f('spi 9F 00 00'), { bus: 'SPI', lines: ['DIG:SPI:TRAN? 9F0000'], ans: 'bytes' });
  assert.equal(f('OUTP?'), null); assert.equal(f('spiral'), null);
  for (const s of ['uart', 'i2c', 'i2c 3C', 'i2c 3C r', 'i2c 3C r 0', 'i2c 3C r 265', 'i2c 99 r 2', 'i2c 3C r 2 00', 'spi', 'spi xyz', 'spi ' + '00'.repeat(265)]) assert.throws(() => f(s), L.EntryError, s);
  // The longest line stays under the unit's 576 characters.
  assert.ok(f('i2c 7F wr 264 ' + 'FF'.repeat(264)).lines[0].length < 576);
});
test('settings: bad saved values go back to the default, faults are named', () => {
  assert.deepEqual(L.readDec(null), L.DEC_DEF); assert.deepEqual(L.readSend({ uart: { baud: 'x', bits: 9 }, every: 1 }), L.SEND_DEF);
  assert.equal(L.readDec({ proto: 'SPI', spi: { cs: -1, mode: 3 } }).spi.mode, 3);
  assert.equal(L.decFault(L.DEC_DEF), null);
  assert.equal(L.decFault({ ...L.DEC_DEF, uart: { ...L.DEC_DEF.uart, rx: 6 } }), 'TX and RX are the same pin.');
  assert.equal(L.tooFast('UART', 57600), null); assert.equal(L.tooFast('I2C', 100_000), null); assert.equal(L.tooFast('SPI', 100_000), null);
  assert.equal(L.tooFast('UART', 115200), null);
  assert.equal(L.tooFast('UART', 230400), '230400 baud has 1.7 samples a bit. Decoding needs 3.4.');
  assert.match(L.tooFast('I2C', 400_000), /^400 kHz has 1 samples/);
});
test('view only and read only refuse what moves the pins', () => {
  for (const s of ['DIG:SPI:TRAN? 9F', 'DIG:I2C:SCAN?', 'DIG:I2C:READ? 72,2', 'DIG:I2C:WRRD? 72,2,00', 'DIG:UART:READ?', 'DIG:OUTP 1,1', 'DIG:MODE SPI']) { assert.ok(viewRefusal(s), s); assert.ok(readRefusal(s), s); }
  for (const s of ['DIG:LEV?', 'DIG:SPI:CONF?', 'DIG:MODE?', 'DIG:LIST?']) { assert.equal(viewRefusal(s), null, s); assert.equal(readRefusal(s), null, s); }
});

class E extends Error { constructor(c, m) { super(m); this.code = c; } }
test('demo unit: pins, modes and errors of the spec', async () => {
  const l = demoLink('?fw=full'), s = x => l.scpi(x), no = (x, code, msg) => assert.rejects(s(x), e => e.code === code && (!msg || e.message === msg), x);
  try {
    const caps = (await s('SYST:CAP?')).split(','); for (const c of ['DIGIO', 'DIGBUS', 'DIGLIST']) assert.ok(caps.includes(c));
    assert.equal(await s('DIG:DIR?'), '0'); assert.equal(await s('DIG:MODE?'), 'OFF'); assert.equal(await s('DIG:LIST?'), 'OFF');
    await s('DIG:OUTP 4,4'); await s('DIG:DIR 4'); assert.equal(+await s('DIG:LEV?') & 4, 4);
    await s('DIG:OUTP 4,0'); assert.equal(+await s('DIG:LEV?') & 4, 0);
    await s('DIG:PULS 2,60000'); assert.equal(+await s('DIG:LEV?') & 4, 4); await sleep(80); assert.equal(+await s('DIG:LEV?') & 4, 0);
    await no('DIG:PULS 3,100', -221); await no('DIG:PULS 2,0', -222); await no('DIG:DIR 256', -222); await no('DIG:DIR', -222);
    // D6 as an output comes back on D7.
    await s('DIG:DIR 64'); assert.equal(+await s('DIG:LEV?') & 0xc0, 0); await s('DIG:OUTP 64,64'); assert.equal(+await s('DIG:LEV?') & 0xc0, 0xc0);
    // A bus takes its pins.
    await s('DIG:DIR 1'); await s('DIG:MODE SPI'); assert.equal(await s('DIG:DIR?'), '0'); await no('DIG:DIR 1', -221); await s('DIG:DIR 16');
    await no('DIG:I2C:SCAN?', -221); await no('DIG:UART:WRIT 41', -221);
    await s('DIG:LIST SPI'); assert.equal(await s('DIG:MODE?'), 'OFF'); await s('DIG:MODE I2C'); assert.equal(await s('DIG:LIST?'), 'OFF');
    await s('DIG:ENAB OFF'); await no('DIG:I2C:SCAN?', -365, 'Port is off'); await no('DIG:DIR 1', -365); assert.equal(await s('DIG:LEV?'), '0'); await s('DIG:ENAB ON');
    assert.equal(await s('DIG:MODE?'), 'OFF');
    await s('DIG:DIR 4'); await s('*RST'); assert.equal(await s('DIG:DIR?'), '0');
  } finally { l.close(); }
});
test('demo unit: SPI, I2C and UART', async () => {
  const l = demoLink('?fw=full'), s = x => l.scpi(x);
  try {
    await s('DIG:SPI:CONF 3000000,0,MSB,LOW'); assert.equal(await s('DIG:SPI:CONF?'), '2941176,0,MSB,LOW');
    await s('DIG:MODE SPI'); assert.equal(await s('DIG:SPI:TRAN? 9F000000'), 'FFEF4018');
    assert.equal(await s('DIG:SPI:TRAN? 030000000000000000'), 'FFFFFFFF506F776572');
    await s('DIG:SPI:CONF 1000000,0,LSB,LOW'); assert.equal(await s('DIG:SPI:TRAN? F9000000'), 'FFF70218');
    await s('DIG:SPI:CONF 1000000,0,MSB,HIGH'); assert.equal(await s('DIG:SPI:TRAN? 9F0000'), 'FFFFFF');
    await assert.rejects(s('DIG:SPI:TRAN? 9F0'), e => e.code === -222); await assert.rejects(s('DIG:SPI:TRAN? ' + '00'.repeat(265)), e => e.code === -222);
    await assert.rejects(s('DIG:SPI:CONF 1000000,4,MSB,LOW'), e => e.code === -222);
    await s('DIG:MODE I2C'); assert.equal(await s('DIG:I2C:SCAN?'), '72,80');
    const t = await s('DIG:I2C:WRRD? 72,2,00'), v = parseInt(t, 16) >> 4; assert.ok(v / 16 > 22 && v / 16 < 27, t);
    await s('DIG:I2C:WRIT 80,2041424344'); assert.equal(await s('DIG:I2C:WRRD? 80,4,20'), '41424344');
    assert.equal(await s('DIG:I2C:WRRD? 80,5,00'), '506F776572'); assert.equal(await s('DIG:I2C:READ? 80,2'), '416E');
    await assert.rejects(s('DIG:I2C:WRIT 60,00'), e => e.code === -365 && e.message === 'No answer from 0x3C');
    await assert.rejects(s('DIG:I2C:CONF 1000001'), e => e.code === -222);
    await s('DIG:UART:CONF 9600,8,N,1'); assert.equal(await s('DIG:UART:CONF?'), '9600,8,N,1');
    await s('DIG:MODE UART'); assert.equal(await s('DIG:UART:READ?'), '0,0,'); await s('DIG:UART:WRIT 48690A'); await sleep(20);
    assert.equal(await s('DIG:UART:READ?'), '0,0,48690A'); assert.equal(await s('DIG:UART:READ?'), '0,0,');
    await s('DIG:UART:CONF 3000000,8,N,1'); for (let i = 0; i < 3; i++) await s('DIG:UART:WRIT ' + '55'.repeat(96)); await sleep(20);
    const r = L.readUart(await s('DIG:UART:READ?')); assert.equal(r.bytes.length, 256); assert.equal(r.lost, 32);
  } finally { l.close(); }
});

/** `n` samples of demo stream bytes with the lines of `bus`, or without for null. */
function frames(bus, from, n, seq0 = 0) {
  const d = new DemoLogic((c, m) => new E(c, m)); if (bus) d.set('DIG:LIST', [bus]);
  const out = [];
  for (let k = 0; k < n; k += 1000) {
    const c = new Uint16Array(2000).fill(9000), f = new Uint8Array(2000); for (let i = 0; i < 2000; i += 2) f[i] = 3;
    out.push(encodeFrame({ seq: seq0 + k / 1000, logicMask: d.mask }, c, f, d.sample(from + k, 1000)));
  }
  return out;
}
let keyN = 0;
const ask = async (x, src, key = `t${++keyN}`) => (await runJob(await engine(), { what: 'logic', of: key, dec: L.decCode(L.DEC_DEF), list: 1e4, ahead: 0, dt: 1 / SPS, lo: 0, hi: 1e12, src, ...x }, rest)).logic;
const live = (parts, at = 0) => ({ kind: 'stream', parts, at, hold: false });
const dec = p => L.decCode({ ...L.DEC_DEF, proto: p });
const rows = (o, p, show = 'text') => { const r = []; for (let i = 0; i < o.list.items.length; i += 6) { const [t0, , k, l, v, e] = o.list.items.subarray(i, i + 6); r.push([t0 / SPS, L.laneText(p, l), L.itemText(k, v, show), L.errText(k, e)]); } return r; };

test('off: the demo frame is the old one byte for byte', () => {
  const [a] = frames(null, 0, 1000); assert.equal(a.length, 64 + 3 * 2000); assert.equal(a[27], 0); assert.deepEqual([...a.subarray(49, 52), ...a.subarray(60, 64)], [0, 0, 0, 0, 0, 0, 0]);
  const [b] = frames('SPI', 0, 1000), v = new DataView(b.buffer); assert.equal(b.length, 64 + 3 * 2000 + 1000); assert.equal(b[27], 15); assert.deepEqual([...b.subarray(49, 52), ...b.subarray(60, 64)], [0, 0, 0, 0, 0, 0, 0]); assert.equal(v.getUint32(56, true) + 2000, 6064); assert.equal(v.getUint32(8, true), b.length);
});
test('demo target: a message at every current peak, decoded', { skip }, async () => {
  const u = await ask({ dec: dec('UART') }, live(frames('UART', 0, SPS))), r = rows(u, 'UART');
  assert.equal(u.baud, 19200); assert.equal(u.ok, SPS); assert.equal(u.mask, 0xc0);
  assert.equal(r.filter(x => x[1] === 'RX').map(x => x[2]).join(' ').replaceAll('space', '_'), 'w a k e LF w a k e LF w a k e LF A T + S E N D = 0 0 LF s l e e p _ 1 0 LF');
  assert.equal(r.filter(x => x[1] === 'TX').map(x => x[2]).join(' '), 'O K LF'); assert.ok(r.every(x => !x[3]));
  for (const [i, t] of [[0, 0.0203], [5, 0.2703], [10, 0.5203]]) assert.ok(Math.abs(r[i][0] - t) < 5e-6, `${r[i][0]} is not ${t}`);
  const i2 = rows(await ask({ dec: dec('I2C') }, live(frames('I2C', 0, SPS))), 'I2C', 'hex');
  assert.deepEqual(i2.slice(0, 7).map(x => x[2]), ['Start', '48 write', '00', 'Restart', '48 read', '18', '80']);
  assert.deepEqual(i2.filter(x => x[3]).map(x => [x[2], x[3]]), [['50 write', 'No answer'], ['50 write', 'No answer']]);
  const sp = await ask({ dec: dec('SPI') }, live(frames('SPI', 0, SPS))), s = rows(sp, 'SPI', 'hex');
  assert.deepEqual(s.slice(0, 8).map(x => x[1][2] + x[2]), ['S9F', 'SFF', 'S00', 'SEF', 'S00', 'S40', 'S00', 'S18']); assert.ok(Math.abs(sp.clock - 1e5) < 1000);
});
test('live in overlapping lots is the same as in one, and old samples go', { skip }, async () => {
  const f = frames('UART', 0, 2 * SPS), want = rows(await ask({}, live(f)), 'UART'), k = 'lots'; let o;
  for (let i = 0; i < f.length; i += 37) o = await ask({}, live(f.slice(Math.max(0, i - 5), i + 37).map(x => x.slice()), Math.max(0, i - 5) * 1000), k);
  assert.deepEqual(rows(o, 'UART'), want); assert.equal(o.ok, 2 * SPS); assert.equal(o.holes, 0); assert.ok(want.length > 60);
  o = await ask({ keep: SPS / 2 }, live(f.slice(-1), 799_000), k); assert.equal(o.last, 800_000); assert.ok(o.first <= 600_000 && o.first > 500_000);
  // Same samples, other settings: nothing is sent again.
  const h = await ask({ dec: L.decCode({ ...L.DEC_DEF, uart: { ...L.DEC_DEF.uart, baud: 9600 } }) }, live([]), k); assert.ok(rows(h, 'UART').some(x => x[3]));
});
test('levels in columns, and samples without logic', { skip }, async () => {
  const a = frames(null, 0, 10_000), b = frames('UART', 0, 10_000, 10), o = await ask({ view: { from: 0, per: 1000, n: 20, items: 100 }, hi: 20_000 }, live([...a, ...b]));
  assert.deepEqual([...o.view.flag], [...Array(10).fill(2), ...Array(10).fill(0)]);
  assert.equal(o.view.high[0], 0); assert.equal(o.view.high[10], 0xc0); assert.equal(o.view.low[10], 0); assert.equal(o.view.low[18], 0x80);
  assert.equal(o.none, 10_000); assert.equal(o.ok, 10_000); assert.equal(o.view.count, 5);
  const few = await ask({ view: { from: 0, per: 1000, n: 20, items: 2 }, hi: 20_000 }, live([...a, ...b])); assert.equal(few.view.items, null); assert.equal(few.view.bands[1][18], 1); assert.equal(few.view.bands[0][18], 0);
});
test('a recording: read in parts, then a crop of it', { skip }, async () => {
  const head = new TextEncoder().encode('PACAP1\n{}\n'), f = frames('UART', 0, 3 * SPS), file = new Blob([head, ...f]);
  const src = { kind: 'file', blob: file, key: 'rec', shift: 0 }, all = rows(await ask({ hi: 3 * SPS }, src), 'UART');
  assert.equal(all.length, 3 * (3 * 5 + 11 + 3 + 9));
  const k = 'seek', mid = rows(await ask({ lo: 1.5 * SPS, hi: 2 * SPS }, src, k), 'UART'); assert.deepEqual(mid, all.filter(x => x[0] > 1.49 && x[0] < 2));
  assert.deepEqual(rows(await ask({ lo: 1.5 * SPS, hi: 2.5 * SPS }, src, k), 'UART'), all.filter(x => x[0] > 1.49 && x[0] < 2.5)); // on from there
  assert.deepEqual(rows(await ask({ lo: 0.2 * SPS, hi: 0.6 * SPS }, src, k), 'UART'), all.filter(x => x[0] > 0.2 && x[0] < 0.6)); // back
  const { bytes, info } = cropBytes(Buffer.concat(f), 100_123, 300_456), c = await ask({ hi: 1e6 }, { ...src, blob: new Blob([head, bytes]), key: 'crop' });
  assert.equal(info.first, 100_123); assert.equal(c.ok, 200_334);
  assert.deepEqual(rows(c, 'UART').map(x => [Math.round((x[0] + info.first / SPS) * 1e5), x[2]]), all.filter(x => x[0] > 0.2503 && x[0] < 0.7511).map(x => [Math.round(x[0] * 1e5), x[2]]));
  const old = await ask({ hi: SPS }, { ...src, blob: new Blob([head, ...frames(null, 0, SPS)]), key: 'old' }); assert.equal(old.ok, 0); assert.equal(old.none, SPS); assert.equal(old.list.total, 0);
});
test('shares for a CSV file, and the CSV of decoded items', { skip }, async () => {
  const o = await ask({ shares: { from: 0, per: SPS / 4, n: 5 } }, live(frames('UART', 0, SPS))), s = o.shares;
  assert.ok(Number.isNaN(s[0])); assert.equal(s[6], 1); assert.ok(Number.isNaN(s[4 * 8 + 6]));
  // "wake\n": low bits of the five bytes, start bits included, at 19200 baud in a quarter second.
  const low = [...'wake\n'].reduce((n, c) => { let z = 1; for (let i = 0; i < 8; i++) z += (c.charCodeAt(0) >> i & 1) ^ 1; return n + z; }, 0);
  assert.ok(Math.abs(1 - s[7] - low / 19200 * 4) < 1e-4, `${s[7]}`);
  assert.equal(L.itemsCsv('I2C', Float64Array.from([400, 440, 4, 0, 0x3c, 4, 440, 480, 0, 0, 44, 0])),
    'time_s,length_s,line,kind,hex,text,error\n0.0010000,0.0001000,,Address write,3C,,No answer\n0.0011000,0.0001000,,Data,2C,",",\n');
});
test('edges of a watched line', { skip }, async () => {
  const m = await engine(), p = new m.Processor(10_000, 1, 10, 0); p.watchLine(7); for (const b of frames('UART', 0, SPS / 2)) p.feed(b);
  const e = [...p.takeEdges()]; assert.ok(Math.abs(-e[0] - 0.0203 * SPS) <= 1, `${e[0]}`); assert.ok(e.every((x, i) => (x < 0) === (i % 2 === 0)));
  assert.equal(p.takeEdges().length, 0); p.watchLine(0); for (const b of frames('UART', SPS / 2, SPS / 2, 200)) p.feed(b); assert.equal(p.takeEdges().length, 0);
});
test('a recording whose reading was stopped is read again', { skip }, async () => {
  const f = frames('UART', 0, 3 * SPS), file = new Blob([new TextEncoder().encode('PACAP1\n{}\n'), ...f]), src = { kind: 'file', blob: file, key: 'halt', shift: 0 };
  const want = rows(await ask({ lo: SPS, hi: 1.3 * SPS }, src), 'UART'), k = 'halted';
  assert.ok(want.length > 5);
  await ask({ lo: 2.5 * SPS, hi: 3 * SPS }, src, k);
  let n = 0;
  await assert.rejects(runJob(await engine(), { what: 'logic', of: k, dec: L.decCode(L.DEC_DEF), list: 1e4, ahead: 0, dt: 1 / SPS, lo: SPS, hi: 1.3 * SPS, src }, async () => { if (++n > 1) throw new Error('stopped'); }), /stopped/);
  assert.deepEqual(rows(await ask({ lo: SPS, hi: 1.3 * SPS }, src, k), 'UART'), want);
});
test('a crop behind frames that never came is the part that was picked', { skip }, async () => {
  const m = await engine(), all = Array.from({ length: 30 }, (_, q) => { const c = new Uint16Array(2000), f = new Uint8Array(2000); for (let i = 0; i < 2000; i += 2) { f[i] = 3; c[i] = 20_000; c[i + 1] = 10_000 + q * 500 + (i >> 1) % 400; } return encodeFrame({ seq: q, first: q * 2000 }, c, f); });
  const read = parts => { const p = new m.Processor(SPS, 1, 10, 0), o = new Float64Array(18 * 4096), r = new Map(); parts.forEach(b => p.feed(b.slice())); p.finish(); for (let k; (k = p.takeLive(o)) > 0;) for (let j = 0; j < k; j++) if (o[j * 18 + 12]) r.set(o[j * 18], o[j * 18 + 1]); return r; };
  const gone = all.filter((_, q) => q < 5 || q > 7), whole = read(gone), { bytes, info } = cropBytes(Buffer.concat(gone), 12_000, 14_999), part = read([bytes]);
  assert.equal(info.first, 12_000); assert.equal(part.size, 3000);
  for (const t of [0, 1500, 2999]) assert.equal(part.get(t), whole.get(12_000 + t), `sample ${t}`);
});
