// A dragged voltage waits for Set. Enter sets it only from its own bar or with the focus nowhere, never from another field.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, fire, find, settle } from './dom.mjs';
import { built, state } from './app.mjs';

test('Enter in another field sets no voltage', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { link } = await import('../src/state/stream.ts');
  const { proposal } = await import('../src/state/volt.ts');
  const { Confirm } = await import('../src/shell/VoltBar.tsx?real');
  const { h } = await import('preact');
  const sent = [];
  link.value = { id: 1, kind: 'demo', where: 'x', onStream: () => () => {}, close() {}, async scpi(l) { if (!l.includes('?')) sent.push(l); return ''; } };
  let got = 0;
  const root = await draw(() => h('div', null, h('input', { id: 'name', onKeyDown: e => { if (e.key === 'Enter') got++; } }),
    h('div', { 'data-anchor': 'V' }, h('div', { role: 'slider' }), h(Confirm, { k: 'V', v: 9 }))));
  const by = f => find(root, f)[0], field = by(n => n.localName === 'input'), bar = by(n => n.getAttribute('role') === 'slider');
  const has = n => { for (; n; n = n.parentNode) if (n.getAttribute?.('data-anchor')) return n; return null; };
  for (const n of find(root, () => true)) n.closest = s => (s.includes('slider') && n === bar ? has(n) : null);
  const press = async el => { proposal.value = { k: 'V', v: 9, at: 'bar' }; el.focus?.(); document.activeElement = el; const e = fire(el, 'keydown', { key: 'Enter' }); await settle(); return e; };
  const e = await press(field);
  assert.deepEqual(sent, []); assert.equal(got, 1, 'the field gets its Enter'); assert.equal(e.defaultPrevented, false); assert.ok(proposal.value, 'it still waits');
  await press(bar); assert.deepEqual(sent, ['VOLT 9']);
  await press(document.body); assert.deepEqual(sent, ['VOLT 9', 'VOLT 9']);
});
