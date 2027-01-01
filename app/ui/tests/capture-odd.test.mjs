// Files that are no recording, or none any more: said in plain words, and no tab opens.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encode } from './unitframes.mjs';

test('a damaged header is told as one, whatever it holds', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { openFile, tabs } = await import('../src/state/capture.ts');
  for (const h of ['null', '[1]', '7', '"x"', '{"a":']) {
    await assert.rejects(openFile(new File([`PACAP1\n${h}\n`, encode(0)], 'x.pacap')), /^Error: Recording header is damaged\.$/, h);
  }
  for (const all of ['', 'hello\nworld\n', 'PACAP1\n{"app"']) await assert.rejects(openFile(new File([all], 'x.pacap')), /^Error: Not a PowerAnalyzer recording\.$/, all);
  assert.equal(tabs.value.length, 0);
});
