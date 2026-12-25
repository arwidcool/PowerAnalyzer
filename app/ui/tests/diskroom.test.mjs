import test from 'node:test';
import assert from 'node:assert/strict';
import { roomText, lastsText } from '../src/state/diskroom.ts';
test('the mockup: 412 GB at 2.43 MB/s is 47 h', () => { assert.equal(roomText(412e9), '412 GB free, about 47 h'); });
test('small and large', () => {
  assert.equal(roomText(2.43e8), '243 MB free, about 1 min'); // 100 s
  assert.equal(roomText(1.5e9), '1.5 GB free, about 10 min'); // 617 s
  assert.equal(lastsText(2.43e6 * 86400 * 5), '5 days');
  assert.equal(lastsText(2.43e6 * 60), '60 s');
  assert.equal(lastsText(1e6), 'no time'); assert.equal(lastsText(0), 'no time');
});
