// "Load only" switched while a recording is open: the Pulses, Checks and Measure tabs count again from the new current. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, settle } from './dom.mjs';
import { built, state } from './app.mjs';

const N = 2048, sleep = ms => new Promise(r => setTimeout(r, ms)), need = { skip: !built && 'wasm pkg not built', timeout: 60_000 };
/** Frames of a unit with its correction: LOW, 3.3 V, a pulse of 100 uA that the capacitors feed in part (as in alone.test.mjs). */
function frames(count) {
  const bump = t => { const x = (t - 60_000) / 1000; return x > 0 && x < 3 ? 100 * Math.sin(Math.PI * x / 3) ** 2 : 0; };
  return Array.from({ length: count }, (_, s) => {
    const b = new Uint8Array(64 + 3 * N), v = new DataView(b.buffer);
    v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true); v.setUint32(12, s, true); v.setUint32(20, s * N, true);
    v.setUint16(24, N, true); v.setUint16(26, 0x58, true); v.setUint32(40, 1_000_000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * N, true);
    const g = !(s & 1) && (s >> 1 & 7) === 7 ? 43934 : 0; b[49] = g & 255; b[50] = g >> 8 & 255; b[51] = g >> 16 & 255;
    for (let k = 0; k < N; k++) {
      const volt = k % 10 === 3 || k % 10 === 7, t = s * N + k;
      v.setUint16(64 + 2 * k, volt ? 13320 : Math.round(1313 + bump(t) * 104.86 + ((t * 7919) % 13) - 6), true); b[64 + 2 * N + k] = volt ? 3 : 0;
    }
    return b;
  });
}
document.baseURI ??= 'http://localhost/';
/** The lab's worker, in this thread. */
globalThis.TestWorker = class {
  postMessage(m) {
    if (m.k !== 'run') return;
    void (async () => {
      const { runJob } = await import('../src/engine/lab/core.ts'), eng = await import('../src/engine/wasm/pkg/pa_wasm.js');
      try { this.onmessage({ data: { k: 'done', n: m.n, out: await runJob(eng, m.job, async () => {}) } }); } catch (e) { this.onmessage({ data: { k: 'failed', n: m.n, error: e.message } }); }
    })();
  }
  terminate() {}
};

test('Load only: pulses, checks and figures of the open recording are counted again', need, async () => {
  await state();
  const { captureFromBlob } = await import('../src/state/recedit.ts');
  const { addTab, tabs, activeTab, MAGIC } = await import('../src/state/capture.ts');
  const { setLoad } = await import('../src/state/alone.ts');
  const A = await import('../src/state/analysis.ts');
  const { useRun } = await import('../src/state/lab.ts');
  const { statsFor } = await import('../src/state/sel.ts');
  const blob = new Blob([MAGIC + JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2026-12-01T00:00:00.000Z', setV: 3.3, limitA: 1 }) + '\n', ...frames(72)]);
  const id = addTab(await captureFromBlob('a', blob)); activeTab.value = id;
  A.addCheck({ kind: 'peak', limit: 1 });
  let run = null;
  const Panel = () => { const t = tabs.value[0]; run = useRun('measure', t, () => ({ t0: t.cap.t0, t1: t.cap.t1, how: 'shown' }), false, 'x', () => ({ before: 0, make: () => ({ what: 'measure', levels: [1, NaN, NaN] }) })); return null; };
  await draw(Panel);
  for (let i = 0; i < 60 && !run?.res; i++) await sleep(50);
  assert.ok(run?.res, run?.error ?? 'no result');
  A.refreshAnalysis();
  const top = () => tabs.value[0].cap.cols(tabs.value[0].cap.t0, tabs.value[0].cap.t1, 1).stats.a[2], was = top(), old = tabs.value[0].cap;
  const near = (a, b, what) => assert.ok(Math.abs(a - b) < 1e-9, `${what}: ${a}, the recording now says ${b}, before ${was}`);
  near(A.measured(A.checked.value).peak, was, 'check before'); near(run.res.out.measure[4], was, 'Measure before');
  setLoad(true, 100);
  for (let i = 0; i < 100 && tabs.value[0].cap === old; i++) await sleep(20);
  await settle(); A.refreshAnalysis(); // as the app does twice a second
  const now = top(); assert.ok(Math.abs(now - was) > 1e-6);
  await sleep(600);
  near(A.measured(A.checked.value).peak, now, 'check'); near(A.analysis.value.stats.a[2], now, 'Pulses tab');
  assert.equal(A.analysis.value.rows.a, tabs.value[0].cap.a, 'the pulses come from the rows shown');
  near(run.res.out.measure[4], now, 'Measure');
  setLoad(false);
});
