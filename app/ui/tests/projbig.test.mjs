// A project whose list of contents is over 4 MB opens like any other: what can be saved can be opened.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('a project with a large list of contents', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { buildProject, openProjectFile } = await import('../src/state/project.ts');
  const { rowsCapture } = await import('../src/state/recedit.ts');
  const { emptyRows } = await import('../src/state/cropmath.ts');
  const { addTab, tabs } = await import('../src/state/capture.ts');
  const r = emptyRows(1); r.n = 1; r.cnt[0] = 1;
  addTab(await rowsCapture('small', { app: 'PowerAnalyzer' }, 1000, r, new Float64Array(16), new Float64Array(10)));
  localStorage.setItem('pa.look', 'x'.repeat(4_300_000)); // a browser keeps 5 MB
  const f = buildProject('big'); localStorage.setItem('pa.look', '');
  assert.equal(await openProjectFile(f), true); assert.equal(tabs.value[0].cap.name, 'small');
  assert.equal(await openProjectFile(new Blob(['PAPROJ1\n{"v":1', 'y'.repeat(9_000_000)])), false, 'no end: refused');
});
