// The device limits and View only belong to the user of this browser: a project neither takes them along nor changes them.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('opening a project keeps the device limit of the user', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { buildProject, openProjectFile } = await import('../src/state/project.ts');
  const mine = JSON.stringify({ list: [{ id: 1, name: 'My part', maxV: 3.6, maxA: 0.2 }], active: 1 });
  const other = JSON.stringify({ list: [], active: null });
  localStorage.setItem('pa.limits', other); localStorage.setItem('pa.connect.view', '0');
  const text = await buildProject('p').text();
  assert.ok(!text.includes('pa.limits') && !text.includes('pa.connect.view'), 'a project holds them');
  // As one saved by an older version.
  const m = JSON.parse(text.split('\n')[1]); m.settings['pa.limits'] = other; m.settings['pa.connect.view'] = '0';
  localStorage.setItem('pa.limits', mine); localStorage.setItem('pa.connect.view', '1');
  assert.equal(await openProjectFile(new Blob(['PAPROJ1\n' + JSON.stringify(m) + '\n'])), true);
  assert.equal(localStorage.getItem('pa.limits'), mine);
  assert.equal(localStorage.getItem('pa.connect.view'), '1');
});
