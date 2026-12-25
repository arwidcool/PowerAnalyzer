// Calibrate current: the unit's answer and the times shown.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { leftText, parseCurCal, spanText, WARM_S } from '../src/state/curcal.ts';
test('the unit\'s answer', () => {
  const c = parseCurCal('1,42,130,1,0.000000120,-0.000003200,0.000067000,0.000000000,4350');
  assert.equal(c.state, 'run'); assert.equal(c.pct, 42); assert.equal(c.left, 130); assert.equal(c.part, 1); assert.deepEqual(c.off, [1.2e-7, -3.2e-6, 6.7e-5]); assert.equal(c.up, 4350);
  assert.equal(parseCurCal('3,10,0,1,0,0,0,0.001240000,90').state, 'load'); assert.equal(parseCurCal('3,10,0,1,0,0,0,0.001240000,90').load, 0.00124);
});
test('no answer, a short one, an unknown state', () => { for (const a of [null, '', '1,2', '9,0,0,0,0,0,0,0,0', '1,x,0,0,0,0,0,0,0']) assert.equal(parseCurCal(a), null); });
test('times', () => {
  assert.equal(spanText(45), '45 s'); assert.equal(spanText(260), '4 min'); assert.equal(spanText(4350), '1 h 12 min'); assert.equal(spanText(7200), '2 h');
  assert.equal(leftText(20), 'Under a minute left'); assert.equal(leftText(61), 'About 2 min left'); assert.equal(WARM_S, 1200);
});
