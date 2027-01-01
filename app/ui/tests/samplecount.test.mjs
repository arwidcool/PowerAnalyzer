import test from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { frame } from './follow-frames.mjs';
import { samplesText } from '../src/state/samplecount.ts';
test('3 s of the unit: 1465 frames of 2048 samples', () => { assert.equal(samplesText(3_000_320, false, 1e6), '1,200,128 current, 600,064 voltage'); });
test('an older firmware, as many of each', () => { assert.equal(samplesText(2_400_000, false, 8e5), '1,200,000 per channel'); });
test('a recording of means has one row for both', () => { assert.equal(samplesText(6000, true, 2000), '3,000 per channel'); });

// 100 packets, 20 of them lost on the way or a third of the currents not measured: still the packing it is
async function of(sps, { lost = false, blank = false }) {
  await state();
  const { captureFromBlob } = await import('../src/state/recedit.ts'), { samplesOf } = await import('../src/state/samplecount.ts');
  const volt = sps === 1e6 ? k => k % 10 === 3 || k % 10 === 7 : k => k % 2 === 1, parts = [];
  for (let s = 0; s < 100; s++) if (!lost || s < 40 || s >= 60) parts.push(frame({ seq: s, first: s * 1000, n: 1000, sps, lostGap: lost && s === 60 ? 20_000 : 0, lostTotal: lost && s >= 60 ? 20_000 : 0,
    ch: k => (volt(k) ? 3 : 0), code: k => (volt(k) ? 20000 : 21000), state: k => (blank && s % 3 === 0 && !volt(k) ? 2 : 0) }));
  return samplesOf(await captureFromBlob('x', new Blob(['PACAP1\n' + JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2027-01-01T00:00:00.000Z', setV: 5, limitA: 1 }) + '\n', ...parts])));
}
const need = { skip: !built && 'wasm pkg not built', timeout: 60_000 };
test('packets lost: 64,000 readings of the current are 32,000 samples of 400 kSPS', need, async () => {
  assert.equal(await of(1e6, {}), '40,000 current, 20,000 voltage');
  assert.equal(await of(1e6, { lost: true }), '32,000 current, 16,000 voltage');
  assert.equal(await of(8e5, { lost: true }), '40,000 per channel');
});
test('a third not measured: each packing is still told apart', need, async () => {
  assert.match(await of(1e6, { blank: true }), /current/);
  assert.match(await of(8e5, { blank: true }), /per channel/);
});
