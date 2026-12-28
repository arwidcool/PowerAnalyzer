import test from 'node:test';
import assert from 'node:assert/strict';
import { NOT_ON_PHONE, clampView, panView, peakAt, pinchView } from '../src/state/phone.ts';

test('one finger: the time under it stays', () => {
  assert.deepEqual(panView(10, 2, 100, 400), [9.5, 11.5]);
  assert.deepEqual(panView(10, 2, -400, 400), [12, 14]);
});

test('two fingers: the time between them stays, the window keeps its ends', () => {
  const [a, b] = pinchView(0, 10, 100, 0.5, 200, 0.5, 1e-5, 600);
  assert.deepEqual([a, b], [2.5, 7.5]);
  const [c, d] = pinchView(0, 10, 100, 0.25, 50, 0.75, 1e-5, 600);
  assert.equal(c + 0.75 * (d - c), 2.5);
  assert.equal(d - c, 20);
  const near = pinchView(0, 10, 1, 0.5, 1e9, 0.5, 1e-5, 600);
  assert.ok(Math.abs(near[1] - near[0] - 1e-5) < 1e-12);
});

test('a view stays inside its recording', () => {
  assert.deepEqual(clampView(-3, 1, 0, 10, 0.1), [0, 4]);
  assert.deepEqual(clampView(8, 12, 0, 10, 0.1), [6, 10]);
  assert.deepEqual(clampView(-50, 50, 0, 10, 0.1), [0, 10]);
});

test('a tap takes the peak beside it, not noise', () => {
  const mx = [1, 1, 1, 9, 1, 1.2, 1];
  assert.equal(peakAt(mx, 1, 2, 2), 3);
  assert.equal(peakAt(mx, 6, 1, 2), 6);
  assert.equal(peakAt(mx, 0, 2, 2), 0);
});

test('only desktop panes and windows are left out', () => {
  for (const id of ['view.lib', 'view.dock', 'view.resetSizes']) assert.ok(NOT_ON_PHONE.test(id), id);
  for (const id of ['view.fit', 'unit.zero', 'file.export', 'settings', 'ana.battery']) assert.ok(!NOT_ON_PHONE.test(id), id);
});
