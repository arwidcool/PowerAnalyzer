// The cause in the Log line "Output off": only what is known.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { noteOff, offCause, LOG_ON } from '../src/state/offcause.ts';

test('nothing known, nothing said', () => assert.equal(offCause([], 1000), null));
test('an order just before is the cause, once', () => {
  noteOff('by you', 1000);
  assert.equal(offCause([], 1500), 'by you');
  assert.equal(offCause([], 1600), null);
});
test('an old order is not', () => { noteOff('by a check', 1000); assert.equal(offCause([], 5000), null); });
test('a new fault counts before an order', () => { noteOff('by you', 1000); assert.equal(offCause(['Over-voltage'], 1100), 'Over-voltage'); });
test('range lines are filtered out at start', () => assert.ok(!LOG_ON.includes('Range') && LOG_ON.includes('Events')));
