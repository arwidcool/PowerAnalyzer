// The sequence kept by another version, or in a project of one: steps this one does not know are left out, the editor opens.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, find, settle } from './dom.mjs';
import { built, state } from './app.mjs';

const any = () => new Proxy(() => {}, { get: (_, k) => (k === 'width' ? 10 : k === Symbol.toPrimitive ? () => 0 : any()), set: () => true, apply: () => any() });
globalThis.getComputedStyle = () => ({ getPropertyValue: () => '' }); globalThis.devicePixelRatio = 1;
globalThis.matchMedia = () => ({ matches: false, addEventListener() {}, removeEventListener() {} });
const make = document.createElementNS; document.createElementNS = (s, n) => Object.assign(make(s, n), n === 'canvas' ? { getContext: any } : {});

test('kept steps that cannot be run are left out', { skip: !built && 'wasm pkg not built' }, async () => {
  const ok = { shape: 'Step', v: 3, i: 0.1, ramp: 0, hold: 1 };
  localStorage.setItem('pa.sequence', JSON.stringify({ steps: [{}, ok, { ...ok, shape: 'Noise' }, null, { ...ok, v: 'x' }, { ...ok, hold: -1 }, { ...ok, v: 5, rec: true, stopA: 0.2 }], repeat: 'x' }));
  await state();
  const { SequenceCenter } = await import('../src/shell/Sequence.tsx?real');
  const { ErrorBoundary } = await import('../src/shell/ErrorBoundary.tsx?real');
  const { h } = await import('preact');
  const root = await draw(() => h(ErrorBoundary, { name: 'x' }, h(SequenceCenter))); await settle();
  const rows = find(root, n => n.localName === 'tr' && n.style?.cssText !== undefined && n.childNodes.some(c => c.localName === 'td')).map(r => r.childNodes.map(c => c.textContent));
  assert.deepEqual(rows.map(r => [r[0], r[1], r[2]]), [['1', 'Step', '3.000 V'], ['2', 'Step', '5.000 V']], root.textContent.slice(0, 200));
  assert.ok(!/NaN|undefined/.test(root.textContent), root.textContent);
});
