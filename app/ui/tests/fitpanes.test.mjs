// Small windows start with the panels at the edge, larger ones as before.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { edgesFor } from '../src/state/fitpanes.ts';

test('panels at the edge by window size', () => {
  assert.deepEqual(edgesFor(1024, 768, false), { lib: true, side: true, dock: true });
  assert.deepEqual(edgesFor(1024, 768, true), { lib: false, side: true, dock: true });
  assert.deepEqual(edgesFor(1280, 720, false), { lib: false, side: true, dock: true });
  assert.deepEqual(edgesFor(1366, 720, false), { lib: false, side: false, dock: true });
  for (const [w, h] of [[1366, 768], [1920, 1080], [3840, 2160]]) assert.deepEqual(edgesFor(w, h, false), { lib: false, side: false, dock: false });
});
