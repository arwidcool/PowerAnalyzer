// Checks kept by another version, or in a project of one: what this one cannot judge is left out, and the page starts.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('a check of a kind not known here is left out', { skip: !built && 'wasm pkg not built' }, async () => {
  const good = { id: 1, kind: 'peak', limit: 0.1 };
  localStorage.setItem('pa.checks', JSON.stringify([good, { id: 2, kind: 'ripple', limit: 1 }, null, { id: 3, kind: 'mean' }]));
  await state();
  const { checks, applyAnalysis } = await import('../src/state/analysis.ts');
  const { checkName, evaluate } = await import('../src/state/checkmath.ts');
  const m = { data: true, lost: 0, peak: 1, mean: 1, vmin: 1, charge: 1, sleep: 1, pulses: [] };
  const all = () => checks.value.map(c => [checkName(c), evaluate(c, m).result]);
  assert.deepEqual(all(), [['Peak current', 'fail']]);
  for (const bad of ['{}', '5', '[{"kind":"ripple","limit":1,"id":4}]']) { applyAnalysis({ 'pa.checks': bad }); assert.deepEqual(all(), [], bad); }
  applyAnalysis({ 'pa.checks': JSON.stringify([{ id: 7, kind: 'ripple', limit: 1 }, good]) }); assert.deepEqual(all(), [['Peak current', 'fail']]);
});
