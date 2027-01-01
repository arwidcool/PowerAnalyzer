// A timed recording holds the time that was asked for. It is counted in samples, the clock of the page gave up to 15 ms less.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { disk, wait } from './recdisk.mjs';

test('a timed recording is as long as it was set', { skip: !built && 'wasm pkg not built' }, async () => {
  await state(); disk();
  const { link } = await import('../src/state/stream.ts');
  const { tabs } = await import('../src/state/capture.ts');
  const { demoLink } = await import('../src/link/demo.ts');
  const R = await import('../src/state/record.ts');
  const demo = demoLink('?demo');
  link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  // The stream first, so that a busy PC does not count: 0.7 s of it, handed over at once.
  const got = []; let bytes = 0; demo.onStream(b => { got.push(b.slice()); bytes += b.length; });
  for (let i = 0; i < 400 && bytes < 1.8e6; i++) await wait();
  demo.close();
  R.recMode.value = 'timed'; R.recLength.value = 0.5;
  await R.startRecording();
  for (const b of got) { R.recordBytes(b); await null; }
  for (let i = 0; i < 100 && R.rec.value; i++) await wait();
  assert.equal(R.rec.value, null, 'it does not stop');
  const c = tabs.value.at(-1).cap, s = c.t1 - c.t0;
  assert.ok(s >= 0.5 && s < 0.53, `${s} s instead of 0.5 s`);
});
