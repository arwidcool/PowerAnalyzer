// A project with a trigger capture, written and read back by the app's own code: its time, its view, its trigger and its
// selection stay where they were.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encodeFrame } from '../src/link/pas1.ts';

test('a trigger capture keeps its times in a project', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { buildProject, openProjectFile } = await import('../src/state/project.ts');
  const { newCapture, addTab, tabs, MAGIC } = await import('../src/state/capture.ts');
  const { mainSel, saveMain, sels } = await import('../src/state/sel.ts');
  const parts = Array.from({ length: 20 }, (_, q) => encodeFrame({ seq: 500 + q, first: q * 2000 }, new Uint16Array(2000).map((_, k) => (k % 2 ? 20_000 : 21_000)), new Uint8Array(2000).map((_, k) => (k % 2 ? 0 : 3))));
  const header = { app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2026-12-01T00:00:00.000Z', setV: 3, limitA: 1 };
  const cap = await newCapture('trig-1', parts.reduce((n, p) => n + p.length, 0));
  cap.start(header); cap.align = () => 1234.5;
  parts.forEach(p => cap.push(p)); cap.end();
  cap.source = new Blob([MAGIC + JSON.stringify(header) + '\n', ...parts]);
  const at = [1234.51, 1234.53];
  const id = addTab(cap, at, 1234.52);
  mainSel.value = { tab: id, t0: 1234.515, t1: 1234.525, o: 1234.515 }; saveMain();
  const was = { t0: cap.t0, t1: cap.t1, n: cap.n };
  const file = buildProject('p');
  assert.equal(await openProjectFile(file), true);
  const t = tabs.value[0], c = t.cap;
  assert.ok(Math.abs(c.t0 - was.t0) < 1e-9 && Math.abs(c.t1 - was.t1) < 1e-9 && c.n === was.n, `from ${c.t0} to ${c.t1} s, it was ${was.t0} to ${was.t1}`);
  assert.deepEqual(t.view, at);
  assert.ok(c.cols(sels.value[0].t0, sels.value[0].t1, 1).stats.n > 0, 'no samples in the selection');
});
