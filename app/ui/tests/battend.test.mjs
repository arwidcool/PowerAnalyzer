import { test } from 'node:test';
import assert from 'node:assert/strict';
import { socAtVolts, endSoc, loadVolts } from '../src/state/battend.ts';
import { ocvAt } from '../src/state/battmath.ts';
import { TYPES } from '../src/state/batttypes.ts';
import { batteryLife } from '../src/state/selmath.ts';

const line = Array.from({ length: 21 }, (_, i) => 3 + i * 0.05); // 3 V empty, 4 V full
const near = (a, b, e = 1e-9) => assert.ok(Math.abs(a - b) <= e * Math.max(1, Math.abs(b)), `${a} is not ${b}`);

test('a straight curve: by hand', () => {
  near(socAtVolts(line, 3.33), 33); near(socAtVolts(line, 4), 100);
  assert.equal(socAtVolts(line, 3), 0); assert.equal(socAtVolts(line, 2), 0); assert.equal(socAtVolts(line, 4.01), 100);
  near(endSoc({ curve: line, cells: 2, res: 0.5, cut: 3.1 }, 0.2), 20); // 0.1 V lost in the cell
  near(loadVolts({ curve: line, cells: 2, res: 0.5, cut: 3.1 }, 20, 0.2), 6.2);
  assert.equal(endSoc({ curve: line, cells: 1, res: NaN, cut: 3 }, 0.1), null);
});
test('every battery type: the same as walking down the curve in small steps', () => {
  for (const t of TYPES) for (const amps of [0, 0.01, 0.1]) {
    let s = 100; while (s > 0 && ocvAt(t.curve, s) - amps * t.res >= t.cut) s -= 0.01;
    assert.ok(Math.abs(Math.max(0, s) - endSoc({ ...t, cells: 1 }, amps)) < 0.011, `${t.id} at ${amps} A: ${s}`);
  }
});
const base = { capacity: 225, selfPct: 0, marginPct: 0, activeA: 0.02, activeS: 1, sleepA: 0, sleepS: 99 };
test('life ends at the cut-off or the margin, whichever comes first', () => {
  const full = batteryLife(base).days;
  let r = batteryLife({ ...base, cutPct: 30 }); near(r.days, full * 0.7); assert.deepEqual([r.byCut, r.leftPct], [true, 30]);
  r = batteryLife({ ...base, cutPct: 30, marginPct: 40 }); near(r.days, full * 0.6); assert.equal(r.byCut, false);
  r = batteryLife({ ...base, cutPct: 0 }); near(r.days, full); assert.equal(r.byCut, false);
  r = batteryLife({ ...base, cutPct: 100 }); assert.deepEqual([r.days, r.byCut], [0, true]);
  assert.equal(batteryLife({ ...base, cutPct: NaN }), null);
  r = batteryLife({ ...base, activeA: 0, cutPct: 100 }); assert.equal(r.days, 0);
});
