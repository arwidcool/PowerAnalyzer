// The demo answers MEASure as the unit does: the Console's own example works there too.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { demoLink } from '../src/link/demo.ts';
import { tripShown, tripSend } from '../src/state/tripnote.ts';

test('MEAS:VOLT?, CURR?, POW? and READ?', async () => {
  const l = demoLink('?demo');
  try {
    await new Promise(r => setTimeout(r, 120));
    const v = Number(await l.scpi('MEAS:VOLT?')), i = Number(await l.scpi('MEASure:CURRent:DC?'));
    assert.ok(Math.abs(v - 3.3) < 0.1, `volts ${v}`); assert.ok(i >= 0 && i < 0.2, `amps ${i}`);
    assert.ok(Number.isFinite(Number(await l.scpi('MEAS:POW?'))));
    assert.equal((await l.scpi('READ?')).split(',').length, 3);
  } finally { l.close(); }
});
test('a trip not set shows 0, and 0 takes it away', () => {
  assert.equal(tripShown('I', 3.3), 0); assert.equal(tripShown('V', 16), 0); assert.equal(tripShown('V', 5), 5);
  assert.equal(tripSend('I', 0), 3.3); assert.equal(tripSend('V', 0), 16); assert.equal(tripSend('I', 0.5), 0.5);
});
