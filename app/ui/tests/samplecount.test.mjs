import test from 'node:test';
import assert from 'node:assert/strict';
import { samplesText } from '../src/state/samplecount.ts';
test('3 s of the unit: 1465 frames of 2048 samples', () => { assert.equal(samplesText(3_000_320, 3, false), '1,200,128 current, 600,064 voltage'); });
test('an older firmware, as many of each', () => { assert.equal(samplesText(2_400_000, 3, false), '1,200,000 per channel'); });
test('a recording of means has one row for both', () => { assert.equal(samplesText(6000, 3, true), '3,000 per channel'); });
