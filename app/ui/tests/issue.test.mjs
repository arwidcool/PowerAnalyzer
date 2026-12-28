import { test } from 'node:test';
import assert from 'node:assert/strict';
import { issueTable } from '../src/state/issue.ts';

test('a Markdown table of the figures', () => {
  assert.equal(issueTable([['Length', '10 ms'], ['Peak current', '118 mA']]), '| Figure | Value |\n|---|---|\n| Length | 10 ms |\n| Peak current | 118 mA |\n');
});
test('a bar or a line break cannot break the table', () => {
  assert.equal(issueTable([['a|b', 'c\nd']]).split('\n')[2], '| a\\|b | c d |');
});
