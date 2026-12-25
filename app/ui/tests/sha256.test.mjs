import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { sha256Plain } from '../src/update/sha256.ts';
const buf = u => u.buffer.slice(u.byteOffset, u.byteOffset + u.byteLength);
test('FIPS 180-2: abc', async () => { assert.equal(await sha256Plain(buf(new TextEncoder().encode('abc'))), 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad'); });
test('every length around a block, and 600 KB, as node has it', async () => {
  for (const n of [0, 1, 55, 56, 57, 63, 64, 65, 119, 120, 128, 600_001]) {
    const u = Uint8Array.from({ length: n }, (_, i) => (i * 31 + 7) & 255);
    assert.equal(await sha256Plain(buf(u)), createHash('sha256').update(u).digest('hex'), String(n));
  }
});
