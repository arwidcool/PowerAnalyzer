// Formulas of the Math tab: values and units against hand sums, and a plain message for every bad formula.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { compile, splitName, engx, unitName } from '../src/state/formula.ts';

/** Runs the steps for one sample without memory: enough for arithmetic. */
function run(src, I = 2, V = 3, t = 5) {
  const p = compile(src).prog, s = [];
  const two = f => { const b = s.pop(), a = s.pop(); s.push(f(a, b)); }, one = f => s.push(f(s.pop()));
  for (let k = 0; k < p.length; k++) switch (p[k]) {
    case 0: s.push(p[++k]); break; case 1: s.push(I); break; case 2: s.push(V); break; case 3: s.push(I * V); break; case 4: s.push(t); break;
    case 10: two((a, b) => a + b); break; case 11: two((a, b) => a - b); break; case 12: two((a, b) => a * b); break; case 13: two((a, b) => a / b); break;
    case 14: two(Math.pow); break; case 15: one(x => -x); break; case 20: one(Math.abs); break; case 21: one(Math.sqrt); break; case 22: one(Math.log10); break;
    case 35: two(Math.min); break; case 36: two(Math.max); break;
    default: throw new Error(`step ${p[k]}`);
  }
  assert.equal(s.length, 1);
  return s[0];
}
const near = (a, b) => assert.ok(Math.abs(a - b) <= 1e-12 * Math.max(1, Math.abs(b)), `${a} is not ${b}`);

test('arithmetic, order of signs and powers', () => {
  near(run('V / I'), 1.5);
  near(run('1 + 2 * 3 - 4 / 8'), 6.5);
  near(run('-2 ^ 2'), -4);
  near(run('2 ^ 3 ^ 2'), 512);
  near(run('2 ^ -1'), 0.5);
  near(run('(I + 1 A) * 2'), 6);
  near(run('8 - 3 - 2'), 3);
  near(run('16 / 4 / 2'), 2);
  near(run('sqrt(I * I) + abs(-3 A)'), 5);
  near(run('log10(I / 1 mA)'), Math.log10(2000));
  near(run('min(I, 1 A) + max(I, 3 A)'), 4);
  near(run('I*V - P'), 0);
  near(run('t + 1 min'), 65);
});
test('numbers with prefixes and units', () => {
  near(run('4.7k'), 4700); near(run('10 kohm * 1 mA'), 10); near(run('2.5e-3 V'), 0.0025); near(run('1 mAh'), 3.6);
  near(run('3 m'), 0.003); near(run('5 µA'), 5e-6); near(run('5 uA'), 5e-6); near(run('.5 MHz'), 5e5); near(run('50 %'), 0.5); near(run('1 mWh'), 3.6);
});
test('units are worked out', () => {
  const u = s => compile(s).unit;
  assert.deepEqual(['V / I', 'integral(I)', 'P * t', 'I * V', 'deriv(V)', 'I ^ 2', 'sqrt(V * V)', '1 / t', 'V / I / I', 'integral(P)', 'I / V', 'I * t / V', 'V * t / I', 'I / 2 A', 'deriv(I)'].map(u),
    ['Ω', 'C', 'J', 'W', 'V/s', 'A²', 'V', 'Hz', 'V/A²', 'J', 'S', 'F', 'H', '', 'A/s']);
  assert.equal(u('lowpass(I, 100 Hz)'), 'A'); assert.equal(u('rms(V, 1 s)'), 'V'); assert.equal(u('max(I, 10 ms)'), 'A');
  assert.equal(compile('I^2').prefix, false);
  assert.equal(unitName([0.5, 0, 0]).text, 'V^0.5');
});
test('time needed before the first value', () => {
  assert.equal(compile('V / I').before, 0);
  near(compile('rms(I, 1 s)').before, 1);
  near(compile('mean(rms(I, 1 s), 0.5 s)').before, 1.5);
  assert.ok(Math.abs(compile('lowpass(I, 100 Hz)').before - 5 / (2 * Math.PI * 100)) < 2e-5);
  assert.equal(compile('mean(integral(I), 1 s)').before, 0);
  assert.equal(compile('rms(I, 1 s)').rawOnly, true); assert.equal(compile('mean(I, 1 s)').rawOnly, false);
});
test('every bad formula has a plain message', () => {
  const bad = {
    '': 'Type a formula.', 'I + V': 'A and V cannot be added.', 'I - 1': 'A and a plain number cannot be subtracted.', 'V / ': 'The formula stops too early.', '(V': 'Closing bracket missing.', 'V)': 'One closing bracket too many.',
    'X + 1': 'Unknown name: X', 'foo(I)': 'Unknown function: foo', 'V I': 'Operator missing between V and I.', '2 (3)': 'Operator missing between 2 and (.', 'I ^ V': 'A power must be a plain number.', 'I ^ (V / 1 V)': 'A needs a fixed power.',
    'log10(I)': 'log10 needs a plain number. Divide by 1 A.', 'rms(I)': 'Use rms(I, 1 s).', 'rms(I, 1)': 'rms needs a time. Use rms(I, 1 s).', 'rms(I, t)': 'rms needs a time. Use rms(I, 1 s).', 'rms(I, 20 s)': 'Window: 2.5 µs to 10 s.',
    'lowpass(I, 1 MHz)': 'lowpass goes up to 200 kHz.', 'lowpass(I, 1 s)': 'lowpass needs a frequency. Use lowpass(I, 100 Hz).', 'min(I, 1 V)': 'A and V cannot be compared.', 'V / 0': 'Division by zero.', 'I # 2': 'Unknown sign: #', '* 2': 'Value missing before *',
    'abs(I, V)': 'abs takes one value.', 'rms': 'rms needs brackets.', '()': 'Value missing before the bracket.', 'sqrt(-1)': 'The formula has no value.', 'integral(2)': 'integral needs I, V, P or t.', 'alert(1)': 'Unknown function: alert',
  };
  for (const [src, msg] of Object.entries(bad)) assert.throws(() => compile(src), e => { assert.equal(e.message, msg, src); return e.constructor.name === 'FormulaError'; }, src);
  assert.throws(() => compile('('.repeat(100) + 'I' + ')'.repeat(99)));
});
test('names', () => {
  assert.deepEqual(splitName('R = V / I'), { name: 'R', src: 'V / I' });
  assert.deepEqual(splitName('V / I'), { name: '', src: 'V / I' });
  for (const [t, m] of [['I = V', 'I is taken.'], ['rms = V', 'rms is taken.'], ['2x = V', 'Name: up to 12 letters and digits.'], ['= V', 'Name missing before =.']]) assert.throws(() => splitName(t), { message: m });
});
test('numbers as text', () => {
  assert.deepEqual([engx(10520, 'Ω'), engx(1.254e-3, 'C'), engx(-3.078e-3, 'A'), engx(0, 'V'), engx(999.99e-6, 'A'), engx(1.4e6, 'Ω', 3), engx(NaN, 'V'), engx(2e-6, 'A²', 4, false)],
    ['10.52 kΩ', '1.254 mC', '-3.078 mA', '0 V', '1.000 mA', '1.40 MΩ', '-', '2.000e-6 A²']);
});
