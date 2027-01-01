// A field or switch takes its name from the start of its row.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { named } from '../src/shell/named.ts';

const el = (row, own = null) => { const a = { 'aria-label': own }; return { a, getAttribute: k => a[k] ?? null, setAttribute: (k, v) => { a[k] = v; }, closest: () => row }; };
const row = (text, has = false) => ({ querySelector: () => null, firstElementChild: { textContent: text, contains: () => has } });
test('the name of a row', () => {
  const x = el(row(' Trip delay ')); named(x); assert.equal(x.a['aria-label'], 'Trip delay');
  const y = el(row('Other'), 'Own'); named(y); assert.equal(y.a['aria-label'], 'Own');
  const z = el(row('12', true)); named(z); assert.equal(z.a['aria-label'], null);
  const n = el(null); named(n); assert.equal(n.a['aria-label'], null); named(null);
});
