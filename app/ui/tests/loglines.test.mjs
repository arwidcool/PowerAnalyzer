// The log of the logic port as lines: line ends, pieces, UTF-8, colour codes, bytes that do not print, copy and save.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import * as G from '../src/state/loglines.ts';
import { readSend, SEND_DEF } from '../src/state/logicmath.ts';

const bytes = s => [...new TextEncoder().encode(s)];
let ids = 0;
const entry = (k, s, at = 1000, bus = 'UART', text) => ({ id: ++ids, at, k, bus, bytes: typeof s === 'string' ? bytes(s) : s, text });
const lines = rows => rows.map(r => r.parts && G.partsText(r.parts));
const all = rows => rows.flatMap(r => r.bytes);
const REAL = 'h7 off\r\nOE off, then both rails off\r\n> ';

test('CR LF, LF and CR end a line, and every byte stays with its line', () => {
  for (const nl of ['\r\n', '\n', '\r']) assert.deepEqual(lines(G.logRows([entry('got', `one${nl}${nl}two`)])), ['one', '', 'two'], JSON.stringify(nl));
  const rows = G.logRows([entry('got', REAL)]);
  assert.deepEqual(lines(rows), ['h7 off', 'OE off, then both rails off', '> ']);
  assert.deepEqual(rows[0].bytes, bytes('h7 off\r\n'));
  assert.deepEqual(all(rows), bytes(REAL));
  assert.deepEqual(rows.map(r => r.head), [true, false, false]);
});
test('pieces cut at every place read as the whole', () => {
  const s = 'h7 off\r\nOE off, then both rails off\r\n\x1b[32mgrön\x1b[0m\t€ 😀\r> ';
  const whole = G.logRows([entry('got', s)]), b = bytes(s);
  assert.deepEqual(lines(whole), ['h7 off', 'OE off, then both rails off', 'grön\t€ 😀', '> ']);
  for (let i = 1; i < b.length; i++) for (let j = i; j < b.length; j += 7) {
    const rows = G.logRows([b.slice(0, i), b.slice(i, j), b.slice(j)].filter(p => p.length).map((p, n) => entry('got', p, 1000 + n * 100)));
    assert.deepEqual(lines(rows), lines(whole), `${i},${j}`);
    assert.deepEqual(rows.map(r => r.bytes), whole.map(r => r.bytes), `${i},${j}`);
    assert.equal(new Set(rows.map(r => r.key)).size, rows.length);
  }
});
test('what keeps pieces apart', () => {
  // A line goes on for two seconds; the time counts from the last bytes of the piece before.
  assert.deepEqual(lines(G.logRows([entry('got', 'ab', 0), entry('got', 'cd', G.JOIN_MS)])), ['ab', 'cd']);
  assert.deepEqual(lines(G.logRows([{ ...entry('got', 'ab', 0), end: 1500 }, entry('got', 'cd', 3000)])), ['abcd']);
  // A CR LF cut in two is one line end, however late the LF is.
  assert.deepEqual(G.logRows([entry('got', 'a\r', 0), entry('got', '\nb', 9000)]).map(r => r.bytes), [[97, 13, 10], [98]]);
  assert.deepEqual(lines(G.logRows([entry('got', '> '), entry('sent', 'h7 off\n'), entry('got', 'ok\r\n')])), ['> ', 'h7 off', 'ok']);
  assert.deepEqual(lines(G.logRows([entry('got', 'x\n', 0), entry('got', 'y', 10)])), ['x', 'y']);
  const two = G.logRows([entry('got', 'x\n', 0), entry('got', 'y', 10)]);
  assert.deepEqual(two.map(r => [r.head, r.at]), [[true, 0], [true, 10]]);
});
test('bytes that do not print stay in sight', () => {
  const t = b => G.partsText(G.textParts(b));
  assert.equal(t([0, 65, 7, 255, 9, 27, 127]), '\\x00A\\x07\\xFF\t\\x1B\\x7F');
  assert.deepEqual(G.textParts([0, 0xfe]), [{ s: 'NUL', x: 0 }, { s: 'FE', x: 0xfe }]);
  // cut UTF-8, a zero width space, a C1 control
  assert.equal(t([0xe2, 0x82]), '\\xE2\\x82');
  assert.equal(t(bytes('\u200b\u0085')), '\\xE2\\x80\\x8B\\xC2\\x85');
  assert.equal(t(bytes('\x1b[1;31mred\x1b[m')), 'red');
  // other escape codes are not colours
  assert.equal(t(bytes('\x1b[2J')), '\\x1B[2J');
  assert.equal(t(bytes('\x1b[3')), '\\x1B[3');
});
test('I2C and SPI: split when all of it is text, else one row', () => {
  assert.deepEqual(lines(G.logRows([entry('got', 'a\r\nb', 0, 'SPI')])), ['a', 'b']);
  assert.equal(G.logRows([entry('got', [0x18, 0x0a, 0x80, 0x0d], 0, 'I2C', '48 read 4')]).length, 1);
  const scan = G.logRows([entry('got', [10, 13, 72], 0, 'I2C', 'Addresses found')]);
  assert.equal(scan.length, 1); assert.equal(scan[0].parts, null); assert.equal(scan[0].label, 'Addresses found');
  const err = G.logRows([entry('err', [], 0, 'I2C', 'No answer from 0x3C')]);
  assert.deepEqual([err.length, err[0].label, err[0].bytes], [1, 'No answer from 0x3C', []]);
});
test('copy and save: one line a row, hex beside its text', () => {
  const at = new Date(2026, 0, 2, 3, 4, 5, 6).getTime();
  assert.equal(G.logText(G.logRows([entry('got', 'ok\r\n\x00', at), entry('sent', [0x9f], at, 'SPI')])), [
    '03:04:05.006\tUART\tGot\t6F 6B 0D 0A\tok\t', '03:04:05.006\tUART\tGot\t00\t\\x00\t', '03:04:05.006\tSPI\tSent\t9F\t\\x9F\t'].join('\n'));
});
test('a saved setting without the view loads', () => {
  const { show, split, ...old } = SEND_DEF;
  assert.deepEqual(readSend({ ...old, proto: 'SPI' }), { ...SEND_DEF, proto: 'SPI' });
  assert.equal(readSend({ show: 'hex', split: 40 }).show, 'hex'); assert.equal(readSend({ split: 40 }).split, 40);
  assert.deepEqual([readSend({ show: 'no', split: 99 }).show, readSend({ split: 99 }).split], [show, split]);
});
