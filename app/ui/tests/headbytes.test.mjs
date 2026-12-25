import { test } from 'node:test';
import assert from 'node:assert/strict';
import { headerBytes, HEAD_MAX, HEAD_ROOM } from '../src/state/headbytes.ts';
import { headLen } from '../src/state/cropmath.ts';

const h = { app: 'PowerAnalyzer', note: 'µ "x"\nline' };
test('header lines read back, with and without room', () => {
  for (const room of [0, HEAD_ROOM]) {
    const b = headerBytes(h, room), txt = new TextDecoder().decode(b);
    assert.equal(b.length, room || new TextEncoder().encode('PACAP1\n' + JSON.stringify(h) + '\n').length);
    assert.equal(txt.split('\n').length, 3); assert.ok(txt.endsWith('\n'));
    assert.deepEqual(JSON.parse(txt.split('\n')[1]), h);
    assert.equal(headLen(b), b.length);
  }
});
test('a header no reader would find is refused', () => {
  assert.throws(() => headerBytes({ note: 'x'.repeat(HEAD_MAX) }), /too long/);
  assert.throws(() => headerBytes({ note: 'x'.repeat(HEAD_ROOM) }, HEAD_ROOM), /too long/);
});
