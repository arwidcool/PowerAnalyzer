import { test } from 'node:test';
import assert from 'node:assert/strict';
import { linkWhy } from '../src/state/linkwhy.ts';
import { TAKEN } from '../src/link/device.ts';

test('each cause has its own words and one action', () => {
  assert.equal(linkWhy(TAKEN + ' Trying again.', 'x').title, TAKEN);
  assert.equal(linkWhy('No live stream from the unit.', 'x').title, 'The unit answers but sends no samples.');
  assert.equal(linkWhy('No samples from the unit. Trying again.', 'x').act, 'retry');
  assert.equal(linkWhy('No link to the unit.', 'pa.local').title, 'No answer from pa.local.');
  assert.equal(linkWhy('Link lost. Reconnecting.', null).title, 'Link to the unit lost.');
  assert.equal(linkWhy('Disconnected.', 'x').act, 'connect');
});
test('words the app does not know are shown as they are', () => {
  assert.deepEqual(linkWhy('Port busy', null), { title: 'Port busy.', fix: '', act: 'connect' });
});
