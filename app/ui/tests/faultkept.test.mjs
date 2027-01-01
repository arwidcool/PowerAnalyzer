// A fault stays until the unit says it is gone. A question without an answer is no answer.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('no answer to SYST:FAUL? does not clear a fault', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { link } = await import('../src/state/stream.ts');
  const { refresh, faultList, faultLog, unit } = await import('../src/state/unit.ts');
  let fault = '33,"Over-voltage"', silent = false;
  const u = id => ({ id, kind: 'demo', where: `unit ${id}`, onStream: () => () => {}, close() {}, async scpi(l) {
    if (l === 'SYST:FAUL?') { if (silent) throw new Error('No answer.'); return fault; }
    return l.startsWith('SYST:CAP?') ? '"PROT";1;0,"No error"' : l === 'OUTP?' ? '0' : '';
  } });
  link.value = u(1); await refresh();
  assert.equal(faultList.value.length, 1); assert.equal(faultLog.value[0].cleared, null);
  silent = true; await refresh();
  assert.equal(faultList.value.length, 1, 'the fault is gone with no word of the unit');
  assert.equal(faultLog.value.length, 1); assert.equal(faultLog.value[0].cleared, null);
  silent = false; fault = '0,"No fault"'; await refresh();
  assert.equal(faultList.value.length, 0); assert.ok(faultLog.value[0].cleared);
  // Another link that does not answer: nothing of the one before is shown as its own.
  fault = '33,"Over-voltage"'; await refresh(); silent = true; link.value = u(2); await refresh();
  assert.equal(unit.value.faults, null);
});
