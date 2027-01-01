// A unit that takes no files says why: another page, another PC or a request that runs.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { pushData } from '../src/update/unit.ts';

test('a refusal has the reason of the unit', async () => {
  const f = globalThis.fetch;
  const say = async error => { globalThis.fetch = async () => new Response(JSON.stringify({ ok: false, error }), { status: 409 }); try { await pushData(JSON.stringify({ app: 'PowerAnalyzer', version: '1', files: [] }), new Map(), () => {}); } catch (e) { return e.message; } };
  try {
    assert.match(await say('another client drives the unit'), /^Another page drives the unit/);
    assert.match(await say('another PC is updating'), /another PC is updating/i);
  } finally { globalThis.fetch = f; }
});
