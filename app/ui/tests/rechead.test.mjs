import test from 'node:test';
import assert from 'node:assert/strict';
import { headExtra, calText, rangeText, rmsOf } from '../src/state/rechead.ts';
const u = { firmware: '26.313', rangeAuto: true, range: 0, cal: '0,NONE,0,0.000000,0,20261217,251', low: '0.0004', mid: '0.04', mode: 'CV' };
test('all told', () => {
  const h = headExtra(u);
  assert.deepEqual(h, { firmware: '26.313', calDate: '2026-12-17', zeroPoints: 251, rangeAuto: true, lowA: 0.0004, midA: 0.04, mode: 'CV' });
  assert.equal(calText(h), '2026-12-17, 251 zero points'); assert.equal(rangeText(h), 'Auto, LOW up to 400 µA, MID up to 40 mA');
});
test('older firmware tells less: left out, shown as -', () => {
  const h = headExtra({ firmware: '', rangeAuto: null, range: -1, mode: null });
  assert.deepEqual(h, {}); assert.equal(calText(h), '-'); assert.equal(rangeText(h), '-'); assert.equal(calText(null), '-');
  assert.equal(headExtra({ ...u, cal: '0,NONE,0,0,0,0,0' }).calDate, undefined, 'never calibrated');
});
test('fixed range', () => { assert.equal(rangeText(headExtra({ ...u, rangeAuto: false, range: 1 })), 'Fixed, MID'); assert.equal(rangeText(headExtra({ ...u, low: undefined })), 'Auto'); });
test('rms from mean and sd: 1, 2, 3, 6 has rms sqrt(12.5)', () => {
  const t = new Float64Array(16); t[0] = 3; t[3] = Math.sqrt(14 / 3); t[9] = 4; t[14] = 3.3;
  const r = rmsOf(t); assert.ok(Math.abs(r.a - Math.sqrt(12.5)) < 1e-12); assert.equal(r.v, 3.3); assert.ok(Number.isNaN(r.p));
  t[3] = NaN; assert.ok(Number.isNaN(rmsOf(t).a)); assert.ok(Number.isNaN(rmsOf(new Float64Array(16)).a));
});
