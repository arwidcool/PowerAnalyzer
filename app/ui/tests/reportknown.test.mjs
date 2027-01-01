// The recording report fed with known packets (those of follow.test.mjs, figures by hand). What the report says
// against the hand count and against what the statistics of the same span and the exported CSV say.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw } from './dom.mjs';
import { built, state } from './app.mjs';
import { frame, VOLT, AMPS } from './follow-frames.mjs';

globalThis.MutationObserver ??= class { observe() {} disconnect() {} };
const need = { skip: !built && 'wasm pkg not built', timeout: 120_000 };
const SPS = 400_000, K = 1000, wait = (ms = 30) => new Promise(r => setTimeout(r, ms));
const IA = AMPS(21000, 0), IB = AMPS(14000, 2), IC = AMPS(30000, 1), IE = (5 * AMPS(23000, 0) + 3 * AMPS(21000, 0)) / 8, V = VOLT(20000);
const pair = r => ({ sps: 800_000, ch: k => (k % 2 ? 3 : r), flags: 0x10 | r });
function frames() {
  const out = [];
  for (let s = 0; s < 168; s++) {
    if (s >= 80 && s < 88) continue; // lost on the way: 8 packets of 1000 slots at 800,000 a second = 10 ms
    const base = { seq: s, first: s * K, n: K };
    if (s < 40) out.push(frame({ ...base, ...pair(0), code: k => (k % 2 ? 20000 : 21000) }));
    else if (s < 80) out.push(frame({ ...base, ...pair(2), code: k => (k % 2 ? 20000 : 14000) }));
    else if (s < 128) out.push(frame({ ...base, ...pair(1), code: k => (k % 2 ? 20000 : 30000), lostGap: s === 88 ? 8 * K : 0, lostTotal: 8 * K, state: k => (s === 100 && k >= 400 && k < 403 ? 1 : 0) }));
    else out.push(frame({ ...base, sps: 1_000_000, flags: 0x10, lostTotal: 8 * K, ch: k => (k % 10 === 3 || k % 10 === 7 ? 3 : 0), code: k => (k % 10 === 3 || k % 10 === 7 ? 20000 : k % 2 ? 21000 : 23000) }));
  }
  return out;
}
const near = (got, want, what, rel = 1e-9) => assert.ok(Math.abs(got - want) <= rel * Math.abs(want), `${what}: ${got}, by hand ${want}`);

test('the report of known samples says the figures worked out by hand', need, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), R = await import('../src/state/record.ts');
  const { captureFromBlob } = await import('../src/state/recedit.ts');
  const { addTab, tabs } = await import('../src/state/capture.ts');
  const { statsFor, addSel } = await import('../src/state/sel.ts');
  const { reportIn } = await import('../src/shell/RecReport.tsx?real');
  const { reportHtml, reportText } = await import('../src/state/recreport.ts');
  const { eng } = await import('../src/shell/format.ts');
  const saved = [], real = URL.createObjectURL, make = document.createElement;
  URL.createObjectURL = b => { saved.push(b); return 'blob:x'; };
  document.createElement = n => Object.assign(make(n), { click() {} });
  Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: undefined });
  S.link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  try {
    R.recMode.value = 'manual'; R.setRecRate(0);
    await R.startRecording(); assert.ok(R.rec.value, `no recording: ${R.recError.value}`);
    for (const f of frames()) R.recordBytes(f);
    await R.stopRecording(); await wait(100);
    const cap = await captureFromBlob('known', saved[0]), id = addTab(cap), tab = tabs.value.find(t => t.id === id);
    const p = cap.n - 80000, Q = (IA * 20000 + IB * 20000 + IC * (20000 + p) + IE * 16000) / SPS, meas = (76000 + p) / SPS;
    addSel('High', '#f00', id, 0.06, 0.07, 0);
    const r = reportIn(tab, ''), text = reportText(r), html = reportHtml(r), w = statsFor(id, cap.t0, cap.t1);

    const t = r.totals;
    near(t.coulombs, Q, 'charge'); near(t.joules, Q * V, 'energy'); near(t.peak, IB, 'peak', 1e-7);
    near(t.mean, Q / meas, 'mean current: charge over the measured time', 2e-5); near(t.mean, w.a[0], 'mean as the statistics say it', 1e-9);
    near(r.runS, (80000 + p) / SPS, 'run time');
    assert.ok(text.includes(`Peak current\t${eng(IB, 'A', 4)}`) && html.includes(`<b>${eng(IB, 'A', 4)}</b>`), 'peak in the text and in the file');
    const sel = r.sels[0];
    assert.equal(sel.mean, eng(IB, 'A', 4), 'selection: mean'); assert.equal(sel.peak, eng(IB, 'A', 4), 'selection: peak');
    assert.equal(sel.from, '0.060 s'); assert.equal(sel.dur, '0.010 s');
    // 8 packets of 1000 slots at 800,000 a second were lost: 10 ms, 4000 of the 400,000 samples a second the recording has
    assert.equal(w.lost, 4000, 'statistics of the whole recording: lost');
    assert.deepEqual([t.skipped, t.unmeasured], [w.skipped, w.unmeasured]);
    const { RecInfo } = await import('../src/shell/RecInfo.tsx?real'), { infoFor } = await import('../src/state/arcui.ts');
    infoFor.value = id; assert.match((await draw(RecInfo)).textContent, /Lost4,000/, 'Recording info'); infoFor.value = null;
    assert.equal(t.lost, w.lost, `the report says ${t.lost} lost samples, the statistics of the same recording ${w.lost}`);
  } finally { URL.createObjectURL = real; document.createElement = make; }
});
