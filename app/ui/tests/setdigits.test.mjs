// Trip delay and discharge time show the digits that are set, and a field that was not changed sets nothing.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { draw, find, fire, settle, typeIn } from './dom.mjs';
import { h } from 'preact';

const need = { skip: !built && 'wasm pkg not built', timeout: 30_000 };
globalThis.matchMedia ??= () => ({ matches: false, addEventListener() {}, removeEventListener() {} });
document.body.classList ??= { toggle() {}, add() {}, remove() {}, contains: () => false };
globalThis.MutationObserver ??= class { observe() {} disconnect() {} };
let U; const sent = [];
/** A unit set to values with digits the whole numbers do not have. It notes what it is told. */
async function unit() {
  await state();
  const S = await import('../src/state/stream.ts'); U = await import('../src/state/unit.ts');
  S.link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi(c) { if (!c.includes('?')) sent.push(c); return ''; } };
  U.unit.value = { ...U.unit.value, setV: 3.30004, limitA: 0.5, ovp: 3.6, output: false, discharge: false };
  U.ext.value = { 'CURR:PROT': '3.3', 'CURR:PROT:DEL': '0.0004', 'OUTP:DISC:TIME': '2.5', 'OUTP:REL': 'AUTO', 'OUTP:DISC:AUTO': '1' };
  await settle(); sent.length = 0;
}
const input = (root, name) => { const r = find(root, e => /^(frow|srow)/.test(e.getAttribute('class') ?? e.className ?? '') && e.textContent.startsWith(name))[0]; assert.ok(r, name); return find(r, e => e.localName === 'input')[0]; };
const enter = async f => { f.focus(); await settle(); fire(f, 'keydown', { key: 'Enter' }); await settle(); f.blur(); await new Promise(r => setTimeout(r, 400)); };

test('left pane: 0.4 ms is 0.4 ms, and Enter on it changes nothing', need, async () => {
  await unit();
  const { ProtPanel } = await import('../src/shell/App.tsx?real');
  const f = input(await draw(() => h(ProtPanel, { rows: true })), 'Trip delay');
  assert.equal(f.value, '0.4');
  await enter(f); assert.deepEqual(sent, []);
  f.focus(); await settle(); await typeIn(f, '0.6'); await enter(f); assert.ok(sent.includes('CURR:PROT:DEL 0.0006'), sent.join());
});
test('Settings: 0.4 ms and 2.5 s, and passing through makes no change', need, async () => {
  await unit();
  const { Settings, settingsPage } = { ...(await import('../src/shell/Settings.tsx?real')), ...(await import('../src/state/view.ts')) };
  for (const [page, name, want] of [['Protection', 'Trip delay', '0.4'], ['Output', 'Discharge time', '2.5']]) {
    settingsPage.value = page;
    const root = await draw(Settings), f = input(root, name);
    assert.equal(f.value, want, name);
    f.focus(); await settle(); f.blur(); await settle();
    const save = find(root, e => e.localName === 'button' && e.textContent === 'Save')[0];
    assert.ok(save.disabled || save.getAttribute('disabled') !== null, `${name}: something to save`);
  }
  settingsPage.value = null; assert.deepEqual(sent, []);
});
test('Enter on digits that were not changed sets no rounded value', need, async () => {
  await unit();
  const { DigitFld } = await import('../src/shell/Readouts.tsx?real'), { Num } = await import('../src/shell/Trigger.tsx?real');
  const root = await draw(() => h(DigitFld, { value: U.unit.value.setV, unit: 'V', cmd: 'VOLT', digits: 4, cur0: 2, max: 15 }));
  fire(find(root, e => e.localName === 'span' && e.on.dblclick)[0], 'dblclick'); await settle();
  await enter(find(root, e => e.localName === 'input')[0]); assert.deepEqual(sent, [], '3.30004 V became 3.3 V');
  const got = [], r2 = await draw(() => h(Num, { value: 0.123, scale: 100, unit: '%', digits: 0, onSet: v => got.push(v) }));
  await enter(find(r2, e => e.localName === 'input')[0]); assert.deepEqual(got, []);
});
