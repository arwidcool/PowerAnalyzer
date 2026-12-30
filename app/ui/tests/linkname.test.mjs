import { test } from 'node:test';
import assert from 'node:assert/strict';
import { linkName } from '../src/link/name.ts';

test('the link is named from the address', () => {
  assert.equal(linkName('10.77.0.1'), 'USB');
  assert.equal(linkName('10.77.0.1:80'), 'USB');
  assert.equal(linkName('192.168.0.101'), 'Ethernet');
  assert.equal(linkName('poweranalyzer.local'), 'Ethernet');
});
