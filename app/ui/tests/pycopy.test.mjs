import { test } from 'node:test';
import assert from 'node:assert/strict';
import { pythonOf } from '../src/state/pycopy.ts';

test('questions are printed, settings only sent', () => {
  assert.equal(pythonOf(['VOLT?', 'VOLT 3.3']),
    'import poweranalyzer\n\n# Settings need Allow control in the app.\nwith poweranalyzer.connect("console") as pa:\n    print(pa.scpi("VOLT?"))\n    pa.scpi("VOLT 3.3")\n');
});
test('questions alone need no control', () => assert.ok(!pythonOf(['*IDN?']).includes('#')));
test('a quote in a line stays inside the string', () => assert.ok(pythonOf(['DIG:X "a"']).includes('pa.scpi("DIG:X \\"a\\"")')));
