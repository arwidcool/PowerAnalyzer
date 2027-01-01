// Answers of real meters, typed values, and when a meter stands still.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { digitsOf, doubt, parseReading, parseTyped, stillOf } from '../src/state/meterread.ts';

const near = (a, b) => Math.abs(a - b) <= Math.abs(b) * 1e-9 + 1e-15;
test('answers of meters', () => {
  for (const [raw, value, unit, step] of [
    ['+1.23456E+00VDC', 1.23456, 'V', 1e-5], ['3.3001 V', 3.3001, 'V', 1e-4], ['+3.30010000E+00\n', 3.3001, null, 1e-8],
    ['-1.2345E-03\r\n', -1.2345e-3, null, 1e-7], ['+1.0E+00\r\n+2.0E+00\r\n', 1, null, 0.1], ['READ?\r\n+3.3001E+0\r\n', 3.3001, null, 1e-4],
    ['0\r3.30012E0,VDC,NORMAL,NONE\r', 3.30012, 'V', 1e-5], ['0\r12.345E-3,ADC,NORMAL,NONE\r', 0.012345, 'A', 1e-6],
    ['NDCV+1.23456E+0', 1.23456, 'V', 1e-5], ['NDCV-1.5E+0', -1.5, 'V', 0.1], ['DCV 3.3001', 3.3001, 'V', 1e-4], ['DC 3.3001 V', 3.3001, 'V', 1e-4], ['DC  0012.5mA', 0.0125, 'A', 1e-4],
    ['12,5 mA', 0.0125, 'A', 1e-4], ['345.6 µA DC', 345.6e-6, 'A', 1e-7], ['345.6uA', 345.6e-6, 'A', 1e-7], ['.5 V', 0.5, 'V', 0.1], ['- 3.3001 V', -3.3001, 'V', 1e-4],
    ['12:03:05 3.3001 V', 3.3001, 'V', 1e-4], ['2027-01-01 12:03:05.25,3.3001 V', 3.3001, 'V', 1e-4], ['CH1: 3.3001V', 3.3001, 'V', 1e-4],
    ['+3.3001000E+00,+1.2E+01,7', 3.3001, null, 1e-7], ['+1.23456789E+00VDC,+0.000SECS,+00000RDNG#', 1.23456789, 'V', 1e-8], ['3300.1 mVDC', 3.3001, 'V', 1e-4], ['V: 3.3', 3.3, 'V', 0.1], ['mV 12.5', 0.0125, 'V', 1e-4],
    ['=3.3001 V;', 3.3001, 'V', 1e-4], ['"3.3001 V"', 3.3001, 'V', 1e-4],
  ]) {
    const r = parseReading(raw);
    assert.ok(r, raw); assert.ok(near(r.value, value), `${raw}: ${r.value}`); assert.equal(r.unit, unit, raw); assert.ok(near(r.step, step), `${raw}: step ${r.step}`); assert.equal(r.over, false, raw);
  }
});
test('over range is never a number', () => {
  for (const raw of ['OVLD', 'OL', 'O.L', '0L', 'OVERLOAD', ' OL V', '9.9E37', '+9.90000000E+37\n', '-9.9E37', '9.91E37', '1E38', 'INF', 'nan', '-----', 'OL mA', 'OVER 3.3 V'])
    assert.ok(parseReading(raw)?.over, raw);
});
test('no number is no reading', () => { for (const raw of ['', '\r\n', 'KEITHLEY', '*IDN?', 'ERR', 'CH4']) assert.equal(parseReading(raw), null, raw); });
test('ohms, hertz and AC are told apart', () => {
  assert.equal(parseReading('1000.2 Ohm').unit, 'other'); assert.equal(parseReading('50.0 Hz').unit, 'other');
  assert.ok(parseReading('3.3 VAC').ac); assert.ok(parseReading('ACV 3.3').ac); assert.ok(!parseReading('3.3 VDC').ac);
});
test('typed values', () => {
  const v = (t, k = 'V', s = 'V') => parseTyped(t, k, s);
  assert.equal(v('3.3001').value, 3.3001); assert.equal(v('3.3001 V').value, 3.3001); assert.equal(v('3,3001').value, 3.3001); assert.equal(v(' 3.3001v ').value, 3.3001);
  assert.ok(near(v('12,5 mA', 'A', 'A').value, 0.0125)); assert.ok(near(v('12.5', 'A', 'mA').value, 0.0125)); assert.ok(near(v('250 uA', 'A', 'mA').value, 250e-6)); assert.ok(near(v('250µA', 'A', 'mA').value, 250e-6));
  assert.ok(near(v('3300 mV').value, 3.3)); assert.ok(near(v('3.3e0').value, 3.3)); assert.ok(near(v('-0.0002').value, -0.0002)); assert.ok(near(v('3.3001').step, 1e-4));
  assert.equal(v(''), null);
  for (const [t, k] of [['abc', 'V'], ['3.3 3.4', 'V'], ['3.3 mA', 'V'], ['3.3 V', 'A'], ['3.3 Hz', 'V'], ['1.2.3', 'V']]) assert.ok(v(t, k).error, t);
});
test('wrong unit, swapped leads and no reading are named', () => {
  assert.equal(doubt('V', 3.301, 3.3), null); assert.equal(doubt('V', 0.0003, 0), null);
  const d = doubt('A', 12.5, 0.0126, 'A'); assert.match(d.text, /mA, not A/); assert.ok(near(d.fix.value, 0.0125)); assert.equal(d.fix.scale, 'mA');
  assert.match(doubt('V', 3300, 3.3, 'V').text, /mV, not V/); assert.match(doubt('V', 3300, 3.3).text, /another unit/);
  assert.match(doubt('V', -3.3, 3.3).text, /swapped/); assert.match(doubt('V', 0, 3.3).text, /no voltage/); assert.match(doubt('A', 0, 0.01).text, /no current/);
  assert.match(doubt('V', 5, 3.3).text, /Too far/);
});
test('a meter that stands still', () => {
  const at = (...v) => v.map((value, i) => ({ t: i * 0.5, value, step: 1e-5 }));
  const s = stillOf('V', at(3.2, 3.3, 3.30001, 3.30002, 3.30001, 3.3, 3.30001));
  assert.ok(s.still); assert.ok(near(s.mean, 3.300010)); assert.ok(Math.abs(s.span - 2e-5) < 1e-12); assert.equal(s.waited, 3); assert.equal(s.all.length, 7);
  assert.ok(!stillOf('V', at(3.3, 3.3, 3.3, 3.3)).still, 'too few');
  assert.ok(!stillOf('V', at(3.3, 3.3, 3.301, 3.3, 3.3)).still, 'a jump');
  assert.ok(!stillOf('V', at(3.3, 3.30002, 3.30004, 3.30006, 3.30008)).still, 'walks one way');
});
test('digits', () => { assert.equal(digitsOf(3.3001, 1e-4), 4.5); assert.equal(digitsOf(3.300123, 1e-6), 6.5); assert.equal(digitsOf(0, 1e-4), null); });
