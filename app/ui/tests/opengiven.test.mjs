// Desktop app: a double click on a .pacap file opens it, at the start and while the app runs.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encode } from './unitframes.mjs';

test('files of the start, then of a second start', { skip: !built && 'wasm pkg not built', timeout: 60_000 }, async () => {
  await state();
  const { tabs } = await import('../src/state/capture.ts'), { openGiven } = await import('../src/shell/openGiven.ts');
  const file = new Uint8Array(await new Blob(['PACAP1\n{}\n', ...Array.from({ length: 1400 }, (_, k) => encode(k))]).arrayBuffer());
  assert.ok(file.length > 8 << 20, 'more than one piece');
  let given = [{ id: 0, file: 'one.pacap', bytes: file.length }], heard = null; const cbs = [];
  window.__TAURI_INTERNALS__ = {
    transformCallback: f => cbs.push(f) - 1,
    async invoke(cmd, a) {
      if (cmd === 'plugin:event|listen') { assert.equal(a.event, 'given'); heard = cbs[a.handler]; return 1; }
      if (cmd === 'open_given') { const g = given; given = []; return g; }
      assert.equal(cmd, 'given_read'); if (a.id === 9) throw 'Disk gone.';
      return file.slice(a.from, a.from + a.len).buffer;
    },
  };
  try {
    await openGiven();
    assert.deepEqual(tabs.value.map(t => t.cap.name), ['one']);
    assert.equal(tabs.value[0].cap.source.size, file.length);
    given = [{ id: 9, file: 'bad.pacap', bytes: 100 }, { id: 1, file: 'two.pacap', bytes: file.length }];
    heard({ event: 'given', payload: null, id: 1 });
    for (let i = 0; i < 400 && tabs.value.length < 2; i++) await new Promise(r => setTimeout(r, 50));
    assert.deepEqual(tabs.value.map(t => t.cap.name), ['one', 'two']);
  } finally { delete window.__TAURI_INTERNALS__; }
});
