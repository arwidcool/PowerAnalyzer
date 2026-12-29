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

import { fitPanes, PLOT_MIN } from '../src/state/fitpanes.ts';
const at = (w, h, dock = 395, more = {}) => fitPanes({ w, h, top: 280, foot: 26, head: 150, folded: 80, lib: 300, side: 340, dock, ...more });
test('a large window shows what is kept', () => {
  assert.deepEqual(at(2560, 1300), { lib: 300, side: 340, dock: 395, libRail: false, sideRail: false, dockRail: false, fold: false });
});
test('the dock gives way first', () => {
  const f = at(1600, 1000);
  assert.equal(f.dock, 1000 - 280 - 26 - 150 - PLOT_MIN); assert.equal(f.fold, false);
});
test('the owner window: the right pane to its rail, the plot keeps its height', () => {
  const f = at(1007, 854);
  assert.deepEqual([f.lib, f.side, f.sideRail, f.libRail], [300, 30, true, false]);
  assert.ok(854 - 280 - 26 - f.dock - (f.fold ? 80 : 150) >= PLOT_MIN);
});
test('a narrow window rails the side panes, the right one first', () => {
  assert.deepEqual([at(820, 1000).lib, at(820, 1000).side], [300, 30]);
  assert.deepEqual([at(700, 1000).lib, at(700, 1000).side], [30, 30]);
});
test('a low window folds the head before the dock goes', () => {
  const f = at(1600, 790, 236);
  assert.deepEqual([f.fold, f.dockRail, f.dock], [true, false, 790 - 280 - 26 - 80 - PLOT_MIN]);
  const g = at(1600, 700, 236);
  assert.equal(g.dockRail, true); assert.equal(g.dock, 30);
});
test('a pane on its rail stays there', () => { const f = at(1600, 1000, null, { side: null }); assert.deepEqual([f.side, f.sideRail, f.dock, f.dockRail], [30, false, 30, false]); });
