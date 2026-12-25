import test from 'node:test';
import assert from 'node:assert/strict';
import { wantRec, recCount, sentSteps, stayWhy, place, STAY_HOLD } from '../src/state/seqrec.ts';
import { runCommands, startCommands } from '../src/state/seqmath.ts';
const s = (hold, rec = false, o = {}) => ({ shape: 'Step', v: 3.3, i: 2, ramp: 0, hold, rec, stopA: null, ...o });
/** The recordings a clock of 50 ms makes, as start and end times. */
function run(steps, repeat) {
  const T = steps.reduce((a, x) => a + (x.shape === 'Sine' ? x.hold : x.ramp + x.hold), 0) * repeat, out = [];
  let on = false;
  for (let k = 0; k * 0.05 <= T + 2; k++) { const e = k * 0.05, w = wantRec(steps, repeat, e, on); if (w !== on) { if (w) out.push([+e.toFixed(2)]); else out[out.length - 1].push(+e.toFixed(2)); on = w; } }
  return out;
}
test('a recorded step lies wholly inside its recording', () => {
  // step 2 is 3 to 5 s of the run
  assert.deepEqual(run([s(3), s(2, true), s(4)], 1), [[2.75, 5.15]]);
});
test('the first step: recording before the start, to just after it', () => {
  assert.equal(wantRec([s(1, true), s(3)], 1, 0, false), true);
  assert.deepEqual(run([s(1, true), s(3)], 1), [[0, 1.15]]);
});
test('each repeat of a step alone is its own recording, close ones are joined', () => {
  // 4 s a round, recorded 2 to 3 s: 2..3, 6..7, 10..11
  const a = [s(2), s(1, true), s(1)];
  assert.deepEqual(run(a, 3).map(x => x.length), [2, 2, 2]); assert.equal(recCount(a, 3), 3); assert.equal(recCount(a, 1000), 1000);
  // rests of 0.5 s: one recording
  const b = [s(0.25), s(1, true), s(0.25)];
  assert.equal(run(b, 5).length, 1); assert.equal(recCount(b, 5), 1); assert.equal(recCount(b, 10000), 1);
  assert.equal(recCount([s(1), s(2)], 7), 0); assert.deepEqual(run([s(1), s(2)], 2), []);
});
test('neighbours share one recording, the count agrees with the clock', () => {
  const a = [s(1, true), s(1, true), s(3), s(1, true)];
  assert.deepEqual(run(a, 1), [[0, 2.15], [4.75, 6.15]]); assert.equal(recCount(a, 1), 2);
  // round the end: last of a round and first of the next
  assert.equal(run(a, 3).length, 4); assert.equal(recCount(a, 3), 4);
});
test('a round shorter than the lead still records, and ends', () => {
  const a = [s(0.01, true), s(0.02)];
  assert.equal(run(a, 100).length, 1); assert.equal(wantRec(a, 100, 3.2, true), false);
});
test('ramps and waves count with their own length', () => {
  const a = [s(1, false, { shape: 'Ramp', ramp: 2 }), s(2, true, { shape: 'Sine', ramp: 0.1 })];
  assert.deepEqual(run(a, 1), [[2.75, 5.15]]);
});
test('stay on: the repeats written out and one long hold at the end', () => {
  const a = [s(1, true), s(2, false, { v: 5, i: 0.4 })], r = sentSteps(a, 3, 'stay');
  assert.equal(r.repeat, 1); assert.equal(r.steps.length, 7);
  assert.deepEqual(r.steps.slice(0, 6).map(x => x.v), [3.3, 5, 3.3, 5, 3.3, 5]);
  const c = runCommands(r.steps, r.repeat);
  assert.equal(c[7], `SOUR:SEQ:ADD HOLD,5,0.4,0,${STAY_HOLD},0`); assert.equal(c[8], 'SOUR:SEQ:REP 1');
  assert.deepEqual(sentSteps(a, 3, 'off'), { steps: a, repeat: 3 });
  assert.equal(stayWhy(255, 1), null); assert.match(stayWhy(256, 1), /256 steps/); assert.match(stayWhy(2, 128), /256/); assert.equal(stayWhy(5, 51), null);
});
test('the last step keeps its stop current while it stays on', () => {
  assert.equal(sentSteps([s(1, false, { stopA: 0.2 })], 1, 'stay').steps[1].stopA, 0.2);
});
test('place in the editor counting', () => {
  const sent = { steps: 7, written: true };
  assert.deepEqual(place(2, sent, 1, 1), { step: 1, run: 1, held: false });
  assert.deepEqual(place(2, sent, 4, 1), { step: 2, run: 2, held: false });
  assert.deepEqual(place(2, sent, 7, 1), { step: 2, run: 3, held: true });
  assert.deepEqual(place(3, { steps: 3, written: false }, 2, 5), { step: 2, run: 5, held: false });
  assert.deepEqual(place(3, null, 2, 5), { step: 2, run: 5, held: false });
});
test('the output comes on at the first step, never at the voltage set before', () => {
  const s = { shape: 'Step', v: 0.5, i: 0.1, ramp: 0, hold: 1, rec: false, stopA: null };
  assert.deepEqual(startCommands(s), ['VOLT 0.5', 'CURR:LIM 0.1']);
  assert.deepEqual(startCommands({ ...s, shape: 'Ramp', v: 5 }), ['VOLT 0', 'CURR:LIM 0.1'], 'a ramp starts at 0 V');
});
