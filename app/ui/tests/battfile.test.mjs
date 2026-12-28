// BATT.TXT: the card file the app and the unit's screen read (state/battfile.ts).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { TYPES } from '../src/state/batttypes.ts';
import { encodeBatts, parseBatts } from '../src/state/battfile.ts';

test('the file gives back every type as it is', () => {
  const s = encodeBatts(TYPES);
  assert.equal(s.length, 64 + TYPES.length * 160);
  const got = parseBatts(s);
  assert.deepEqual(got, TYPES.map(t => ({ id: t.id, name: t.name, capAh: t.capAh, res: t.res, cut: t.cut, curve: t.curve })));
});

test('a damaged file is refused', () => {
  const s = encodeBatts(TYPES);
  assert.equal(parseBatts(''), null);
  assert.equal(parseBatts(s.slice(0, -1)), null);
  assert.equal(parseBatts(s.replace('NMC', 'NMD')), null);
  assert.equal(parseBatts(s.replace('PABATT01', 'PABATT02')), null);
});
