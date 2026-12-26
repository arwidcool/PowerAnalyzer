import test from 'node:test'; import assert from 'node:assert/strict';
import { PACE, SLOWEST, paceFor } from '../src/state/pace.ts';
test('late data alone does not slow the plot', () => { for (const b of [0, 0.05, 0.2, 3]) assert.equal(paceFor(b, 3), PACE); });
test('a drawing that takes long gives way, only while the data is late', () => { assert.equal(paceFor(0.2, 8), 20); assert.equal(paceFor(0, 8), PACE); });
test('never under 30 a second', () => { for (const c of [10, 30, 200]) assert.ok(paceFor(9, c) <= SLOWEST); });
