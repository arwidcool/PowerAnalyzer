// A file that holds no sample: said, and no empty tab. The same for a recording that got none.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encode } from './unitframes.mjs';

const need = { skip: !built && 'wasm pkg not built', timeout: 60_000 };
const head = (more = {}) => JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2027-01-01T00:00:00.000Z', setV: 5, limitA: 1, ...more }) + '\n';

test('a file of raw samples, one of means and one in parts, all without a sample', need, async () => {
  await state();
  const { openParts, tabs } = await import('../src/state/capture.ts'), { rowsHead } = await import('../src/state/rowfile.ts');
  for (const files of [
    [new File(['PACAP1\n' + head()], 'a.pacap')],
    [new File(['PACAP1\n' + head(), encode(0).subarray(0, 50)], 'cut.pacap')],
    [new File(['PACAV1\n' + head({ rows: rowsHead(1000) })], 'm.pacap')],
    [1, 2].map(part => new File(['PACAP1\n' + head({ part })], `p-p0${part}.pacap`)),
  ]) await assert.rejects(openParts(files), /^Error: No samples in the recording\.$/, files[0].name);
  assert.equal(tabs.value.length, 0);
  await openParts([new File(['PACAP1\n' + head(), encode(0), encode(1)], 'b.pacap')]);
  assert.equal(tabs.value.length, 1, 'one with samples opens');
});

test('a recording stopped before the first sample', need, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), R = await import('../src/state/record.ts'), { tabs } = await import('../src/state/capture.ts');
  const real = URL.createObjectURL, make = document.createElement, n = tabs.value.length;
  URL.createObjectURL = () => 'blob:x';
  document.createElement = x => Object.assign(make(x), { click() {} });
  Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: undefined });
  S.link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  try {
    R.recMode.value = 'manual';
    for (const rate of [0, 1000]) {
      R.setRecRate(rate);
      await R.startRecording(); assert.ok(R.rec.value, `no recording: ${R.recError.value}`);
      await R.stopRecording();
      assert.equal(R.rec.value, null); assert.equal(tabs.value.length, n, 'no empty tab');
      if (!rate) assert.equal(R.recError.value, 'No samples in the recording.');
    }
  } finally { URL.createObjectURL = real; document.createElement = make; S.link.value = null; }
});
