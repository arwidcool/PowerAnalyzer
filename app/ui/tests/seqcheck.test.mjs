import test from 'node:test';
import assert from 'node:assert/strict';
import { checkSequence, limitWords, timeTicks, V_STEP } from '../src/state/seqcheck.ts';
const s = (o = {}) => ({ shape: 'Step', v: 3.3, i: 2, ramp: 0, hold: 1, rec: false, stopA: null, ...o });
const L = { v: 15, i: 3, trip: 3.6 };
test('the mockup sequence is clean', () => {
  const six = [s({ shape: 'Ramp', ramp: 0.2, hold: 0 }), s({ shape: 'Hold', hold: 2 }), s({ v: 2.9 }), s({ v: 2.4, i: 1 }), s({ shape: 'Ramp', v: 1.8, i: 1, ramp: 0.15 }), s({ shape: 'Ramp', i: 1, ramp: 0.2, hold: 0.9 })];
  assert.deepEqual(checkSequence(six, L), []); assert.equal(limitWords(six), '2 A, then 1 A');
});
test('each problem names its step', () => {
  assert.deepEqual(checkSequence([s(), s({ v: 5 })], L), ['Step 2: reaches the 3.6 V trip.']);
  assert.deepEqual(checkSequence([s({ v: 16 })], L), ['Step 1: over the 15 V ceiling.']);
  assert.deepEqual(checkSequence([s({ i: 3.2 })], L), ['Step 1: over the 3 A ceiling.']);
  assert.deepEqual(checkSequence([s({ hold: 0.0002 })], L), ['Step 1: shorter than 250 µs.']);
  assert.deepEqual(checkSequence([s({ hold: 0.00025 })], L), []);
  assert.deepEqual(checkSequence([s({ shape: 'Sine', ramp: 0.0005 })], L), ['Step 1: period under 1 ms.']);
  assert.deepEqual(checkSequence([s({ shape: 'Square', ramp: 2 })], L), ['Step 1: shorter than its period.']);
  assert.deepEqual(checkSequence([s({ stopA: 2.5 })], L), ['Step 1: stop current over its limit.']);
  assert.deepEqual(checkSequence([], L), ['No steps.']);
  assert.deepEqual(checkSequence([s({ v: 5 })], { ...L, trip: null }), []);
});
test('limit words', () => { assert.equal(limitWords([s(), s()]), '2 A'); assert.equal(limitWords([s(), s({ i: 1 }), s()]), '1 to 2 A'); });
test('time ticks: 6.5 s in whole seconds', () => {
  assert.deepEqual(timeTicks(6.5), [0, 1, 2, 3, 4, 5, 6]); assert.deepEqual(timeTicks(3.2), [0, 0.5, 1, 1.5, 2, 2.5, 3]);
  assert.deepEqual(timeTicks(0.008), [0, 0.001, 0.002, 0.003, 0.004, 0.005, 0.006, 0.007, 0.008]); assert.deepEqual(timeTicks(0), [0]);
});
test('set step: 2.5 V over 65536, times 6.2356', () => { assert.ok(Math.abs(V_STEP - 2.5 / 65536 * 6.2356) < 1e-7); });
