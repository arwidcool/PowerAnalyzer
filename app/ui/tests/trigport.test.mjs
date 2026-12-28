import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { NO_ACTS, actOf, newPulses, readOwn, readPulses, unitAct, unitWhen, whenOf } from '../src/state/trigportmath.ts';
import { demoLink } from '../src/link/demo.ts';
const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), have = existsSync(pkg + 'pa_wasm.js');

test('the actions of the unit and of the app', () => {
  for (const a of ['on', 'off', 'seq']) assert.equal(actOf(unitAct(a), 'mark'), a);
  assert.equal(unitAct('mark'), 'NONE');
  assert.equal(actOf('NONE', 'mark'), 'mark'); assert.equal(actOf('NONE', ''), 'none'); assert.equal(actOf(undefined, 'x'), 'none');
  for (const w of ['on', 'off', 'limit', 'step', 'fault']) assert.equal(whenOf(unitWhen(w), true, false), w);
  assert.equal(whenOf('BUS', true, false), 'trig'); assert.equal(whenOf('BUS', false, true), 'rec'); assert.equal(whenOf('BUS', false, false), 'none');
});
test('what the app does on a pulse is kept, also from the versions with one word', () => {
  assert.deepEqual(readOwn('mark'), { ...NO_ACTS, mark: true }); assert.deepEqual(readOwn('rec'), { ...NO_ACTS, rec: 'start' }); assert.deepEqual(readOwn('toggle'), { ...NO_ACTS, rec: 'toggle' });
  for (const bad of [null, '', 'x', '{', '{"volt":99,"rec":"y","mark":1}']) assert.deepEqual(readOwn(bad), NO_ACTS);
  const all = { mark: true, rec: 'stop', volt: 3.6, zero: true }; assert.deepEqual(readOwn(JSON.stringify(all)), all);
});
test('new pulses, oldest first', () => {
  assert.equal(readPulses(null), null); assert.equal(readPulses('x,1'), null);
  const p = readPulses('3,5,500,400,300,200,100');
  assert.deepEqual(newPulses(p, -1), { at: [], missed: 0 });
  assert.deepEqual(newPulses(p, 5), { at: [], missed: 0 });
  assert.deepEqual(newPulses(p, 3), { at: [400, 500], missed: 0 });
  assert.deepEqual(newPulses({ ...p, n: 9 }, 2), { at: [100, 200, 300, 400, 500], missed: 2 });
  assert.deepEqual(newPulses({ run: 1, n: 1, at: [7] }, 40), { at: [7], missed: 0 }); // restarted
});
test('the demo sends one pulse a second and the engine knows its time', { skip: !have }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const p = new m.Processor(10000, 1, 10, 0), l = demoLink('');
  const stop = l.onStream(b => { p.feed(b); });
  await l.scpi('TRIG:PORT IN');
  assert.match(await l.scpi('TRIG:EVEN?'), /^\d+,0$/);
  await new Promise(r => setTimeout(r, 2600));
  const r = readPulses(await l.scpi('TRIG:EVEN?')); stop(); l.close();
  assert.ok(r.n >= 2, `${r.n} pulses`);
  const t = r.at.map(a => p.placeTime(r.run, a));
  assert.ok(t.every(isFinite), t.join()); assert.ok(Math.abs(t[0] - t[1] - 1) < 1e-3, `${t[0] - t[1]} s apart`);
  assert.ok(isNaN(p.placeTime(r.run + 5, r.at[0])));
});
