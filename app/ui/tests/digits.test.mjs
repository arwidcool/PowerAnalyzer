// Steps of the Set digits while the step before is on its way to the unit: none is lost.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, find, fire } from './dom.mjs';
import { built, state } from './app.mjs';

test('three quick steps of 0.1 V are 0.3 V', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { h } = await import('preact');
  const { link } = await import('../src/state/stream.ts');
  const { unit } = await import('../src/state/unit.ts');
  const { DigitFld } = await import('../src/shell/Readouts.tsx?real');
  const wait = ms => new Promise(r => setTimeout(r, ms));
  let volt = 3; const sent = [];
  link.value = { id: 1, kind: 'demo', where: 'x', onStream: () => () => {}, close() {}, async scpi(l) {
    if (l.startsWith('VOLT ')) { sent.push(l); await wait(150); volt = Number(l.slice(5)); return ''; }
    return l === 'VOLT?' ? String(volt) : '';
  } };
  unit.value = { ...unit.value, setV: 3 };
  const root = await draw(() => h(DigitFld, { value: unit.value.setV, unit: 'V', cmd: 'VOLT', digits: 4, cur0: 2, max: 15 }));
  const fld = find(root, n => /\bdfld\b/.test(n.className ?? n.getAttribute('class') ?? ''))[0];
  const up = () => fire(fld, 'keydown', { key: 'ArrowUp' });
  up(); await wait(300);      // the first is being sent
  up(); await wait(170);      // the unit has the first, the second waits
  up(); await wait(900);
  assert.equal(sent.at(-1), 'VOLT 3.3', sent.join(', '));
  assert.ok(root.textContent.startsWith('3.3000'), root.textContent);
});
