import test from 'node:test';
import assert from 'node:assert/strict';
import { limitMoment, faultMoment } from '../src/state/faultmoment.ts';
import { faultName, faultSaid } from '../src/state/faultwords.ts';
import { demoLink } from '../src/link/demo.ts';

test('turned off at the limit: the cut is where the current ends, not where the voltage fell', () => {
  const n = 100, t = Array.from({ length: n }, (_, i) => i / 100), v = t.map(x => (x < 0.3 ? 3.3 : 0.01)), a = t.map(x => (x < 0.3 ? 1e-5 : x < 0.4 ? 0.5 : 0));
  const r = { n, t, vmin: v, vmax: v, amax: a, cnt: t.map(() => 1) };
  assert.equal(limitMoment(r).t, 0.4); assert.equal(limitMoment(r).amps, 0.5); assert.equal(faultMoment(r).t, 0.3);
  assert.equal(limitMoment({ ...r, amax: a.map(() => 0.5) }), null, 'still flowing');
});
test('names', () => { assert.equal(faultName(58, 'LIMIT_OFF'), 'Off at the limit'); assert.equal(faultName(56, 'Disturbed. Power off for 30 s.'), 'Disturbed reading'); assert.equal(faultName(33, 'ovp_trip'), 'Over-voltage'); });
test('a fault that leaves the output on is no trip', () => {
  assert.equal(faultSaid(33, 'Over-voltage', true), 'Over-voltage trip'); assert.equal(faultSaid(38, 'Fonts', false), 'Fonts');
  assert.equal(faultSaid(59, faultName(59, 'Watchdog. Output off.'), true), 'Watchdog'); assert.equal(faultSaid(58, faultName(58, 'LIMIT_OFF'), true), 'Off at the limit');
});
test('the stand-in answers as ag-limit wrote it', async () => {
  const l = demoLink('');
  try {
    assert.equal(await l.scpi('CURR:LIM:MODE?'), 'HOLD'); assert.match(await l.scpi('SYST:CAP?'), /ATLIMIT/);
    await l.scpi('CURR:LIM:MODE TRIP'); await l.scpi('SOUR:CURR:LIM:DEL 0.234'); assert.equal(await l.scpi('CURR:LIM:MODE?;:CURR:LIM:DEL?'), 'TRIP;0.200000');
    assert.equal(await l.scpi('CURR:LIM?'), '0.500000'); assert.equal(await l.scpi('CURR:LIM:STAT?'), 'NONE');
  } finally { l.close(); }
});
