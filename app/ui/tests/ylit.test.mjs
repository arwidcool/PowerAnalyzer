// The Y scale button: dark while every track fits, lit for fixed limits or max hold.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { yLit } from '../src/state/ymath.ts';

const t = (I, V = 'fit', P = 'fit') => ({ I: { mode: I }, V: { mode: V }, P: { mode: P } });
test('lit only when something is set', () => {
  assert.equal(yLit(t('fit')), false);
  assert.equal(yLit(t('max')), true);
  assert.equal(yLit(t('fit', 'fixed')), true);
  assert.equal(yLit(t('fit', 'fit', 'max')), true);
});
