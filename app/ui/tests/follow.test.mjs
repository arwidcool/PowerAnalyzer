// One known number followed the whole way: packets as the unit sends them, through the recorder, the saved file, the file
// opened again, the statistics of a span, the Export dialog (both CSV kinds), Downsample and a recording of means.
// Every figure is worked out here by hand from the codes (follow-frames.mjs) and compared with what the app's own code gives.
// In the packets: a range change, packets lost on the way, a pause of the converter and the other packing (1 000 000 a second).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, fire, find, settle } from './dom.mjs';
import { built, state } from './app.mjs';
import { frame, VOLT, AMPS } from './follow-frames.mjs';

globalThis.MutationObserver ??= class { observe() {} disconnect() {} };
const need = { skip: !built && 'wasm pkg not built', timeout: 120_000 };
const SPS = 400_000, K = 1000, wait = (ms = 30) => new Promise(r => setTimeout(r, ms));
// A: LOW, 0 to 50 ms. B: HIGH, to 100 ms. 8 packets lost, 10 ms. C: MID, 50 ms with one pause. E: LOW, the other packing, 40 ms.
const IA = AMPS(21000, 0), IB = AMPS(14000, 2), IC = AMPS(30000, 1), IE = (5 * AMPS(23000, 0) + 3 * AMPS(21000, 0)) / 8, V = VOLT(20000);
const pair = r => ({ sps: 800_000, ch: k => (k % 2 ? 3 : r), flags: 0x10 | r });
function frames() {
  const out = [];
  for (let s = 0; s < 168; s++) {
    if (s >= 80 && s < 88) continue; // lost on the way
    const base = { seq: s, first: s * K, n: K };
    if (s < 40) out.push(frame({ ...base, ...pair(0), code: k => (k % 2 ? 20000 : 21000) }));
    else if (s < 80) out.push(frame({ ...base, ...pair(2), code: k => (k % 2 ? 20000 : 14000) }));
    else if (s < 128) out.push(frame({ ...base, ...pair(1), code: k => (k % 2 ? 20000 : 30000), lostGap: s === 88 ? 8 * K : 0, lostTotal: 8 * K, state: k => (s === 100 && k >= 400 && k < 403 ? 1 : 0) }));
    else out.push(frame({ ...base, sps: 1_000_000, flags: 0x10, lostTotal: 8 * K, ch: k => (k % 10 === 3 || k % 10 === 7 ? 3 : 0), code: k => (k % 10 === 3 || k % 10 === 7 ? 20000 : k % 2 ? 21000 : 23000) }));
  }
  return out;
}
const near = (got, want, what, rel = 1e-12) => assert.ok(Math.abs(got - want) <= rel * Math.abs(want), `${what}: ${got}, by hand ${want}`);

test('known samples: recorder, file, statistics, both CSV exports, downsample and means give the figures worked out by hand', need, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), R = await import('../src/state/record.ts');
  const { captureFromBlob, downsampleTab } = await import('../src/state/recedit.ts');
  const { addTab, tabs, activeTab } = await import('../src/state/capture.ts');
  const { statsFor } = await import('../src/state/sel.ts');
  const { Dialogs } = await import('../src/shell/Dialogs.tsx?real');
  const { openDialog, dialog } = await import('../src/state/ui.ts');
  const saved = [], real = URL.createObjectURL, make = document.createElement;
  URL.createObjectURL = b => { saved.push(b); return 'blob:x'; };
  document.createElement = n => Object.assign(make(n), { click() {} });
  Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: undefined });
  S.link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  const all = frames();
  /** Record, feed every packet, stop: the saved file. rate 0: every sample. */
  const record = async rate => {
    R.recMode.value = 'manual'; R.setRecRate(rate); saved.length = 0;
    await R.startRecording(); assert.ok(R.rec.value, `no recording: ${R.recError.value}`);
    for (const f of all) R.recordBytes(f);
    await R.stopRecording(); await wait(100);
    assert.equal(R.recError.value, null); assert.equal(saved.length, 1, 'one file');
    return saved[0];
  };
  /** The Export dialog, as a user: the format, the whole record, Power too, Export. The lines of the file. */
  const exportCsv = async (id, format) => {
    activeTab.value = id; saved.length = 0; openDialog('export');
    const root = await draw(Dialogs), by = (role, text) => find(root, e => e.getAttribute('role') === role && e.textContent.includes(text))[0];
    fire(by('radio', format), 'click'); await settle();
    fire(find(root, e => e.localName === 'button' && e.textContent === 'Whole record')[0], 'click'); await settle();
    const power = by('checkbox', 'Power'); if (power.getAttribute('aria-checked') !== 'true') { fire(power, 'click'); await settle(); }
    fire(find(root, e => e.localName === 'button' && e.getAttribute('data-primary') !== null)[0], 'click');
    for (let i = 0; i < 400 && (dialog.value || !saved.length); i++) await wait(50);
    root.remove();
    assert.equal(saved.length, 1, `${format}: no file`);
    const l = (await saved[0].text()).split('\n').filter(x => x && !x.startsWith('#'));
    return { head: l[0], rows: l.slice(1).map(x => x.split(',')) };
  };
  try {
    // 1. the recorder and the file opened again
    const cap = await captureFromBlob('known', await record(0)), id = addTab(cap);
    const c = cap.counters, t = cap.totals;
    assert.deepEqual([c[0], c[4], c[6], c[8], c[9]], [160, 8000, 1, 3, 0], 'packets, lost, holes, skipped, not measured');
    const p = cap.n - 80000; // the points the pause took: 4 or 6 slots of the converter
    assert.ok(p === 2 || p === 3, `pause of ${p} points`);
    const Q = (IA * 20000 + IB * 20000 + IC * (20000 + p) + IE * 16000) / SPS;
    near(t[5], Q, 'charge'); near(t[6], Q * V, 'energy'); near(t[4], V, 'mean voltage'); near(t[1], IA, 'lowest current'); near(t[2], IB, 'highest current');
    assert.equal(t[7], 4000, 'points in the hole'); near(cap.t1, (80000 + p - 1) / SPS, 'time of the last point');
    // 2. statistics of a span, as the cursors and the Selections table read them
    const st = (a, b) => statsFor(id, a, b);
    const w = st(cap.t0, cap.t1);
    near(w.q, Q, 'span: charge'); near(w.e, Q * V, 'span: energy'); assert.equal(w.lost, 4000); near(w.dur, (76000 + p) / SPS, 'span: measured time');
    near(w.a[1], IA, 'span: lowest', 1e-7); near(w.a[2], IB, 'span: highest', 1e-7);
    near(st(0.01, 0.02).a[0], IA, 'LOW'); assert.equal(st(0.01, 0.02).fine, 0);
    near(st(0.06, 0.07).a[0], IB, 'HIGH'); assert.equal(st(0.06, 0.07).fine, 2);
    near(st(0.13, 0.14).a[0], IC, 'MID'); assert.equal(st(0.13, 0.14).fine, 1);
    near(st(0.17, 0.18).a[0], IE, 'the other packing', 1e-5);
    near(st(0.049, 0.051).q, (IA * 400 + IB * 401) / SPS, 'over the range change');
    const hole = st(0.095, 0.115); near(hole.q, (IB * 2000 + IC * 2001) / SPS, 'over the hole'); assert.equal(hole.lost, 4000); near(hole.dur, 4001 / SPS, 'over the hole: time');
    const pause = st(0.125, 0.126); near(pause.a[0], IC, 'over the pause'); near(pause.q, IC * 401 / SPS, 'over the pause: charge'); assert.equal(pause.lost, 0);
    // 2b. the plot: 80 columns of 2.5 ms, lowest and highest of each, the range, the hole marked
    const pc = cap.cols(0, 0.2, 80), col = (i, lo, hi, rg) => { near(pc.amps.mn[i], lo, `column ${i}: lowest`, 1e-7); near(pc.amps.mx[i], hi, `column ${i}: highest`, 1e-7); assert.equal(pc.range[i], rg, `column ${i}: range`); assert.equal(pc.gaps[i], 0, `column ${i}: gap`); };
    for (let i = 1; i < 20; i++) col(i, IA, IA, 0);
    for (let i = 20; i < 40; i++) col(i, IB, IB, 2);
    for (let i = 40; i < 44; i++) assert.equal(pc.gaps[i], 1, `column ${i}: the hole`);
    for (let i = 44; i < 64; i++) col(i, IC, IC, 1);
    for (let i = 65; i < 80; i++) col(i, AMPS(22000, 0), AMPS(23000, 0), 0);
    // 3. Export, CSV of every sample
    const one = await exportCsv(id, 'CSV, every sample');
    assert.equal(one.head, 'Time s,Current A,Voltage V,Power W,Range,Gap'); assert.equal(one.rows.length, cap.n);
    const at = s => one.rows[Math.round(s * SPS)];
    assert.deepEqual(at(0.025), ['0.025', IA.toPrecision(7), V.toPrecision(7), (IA * V).toPrecision(7), '0', '0']);
    assert.deepEqual(at(0.075), ['0.075', IB.toPrecision(7), V.toPrecision(7), (IB * V).toPrecision(7), '2', '0']);
    assert.deepEqual(at(0.105).slice(0, 5), ['0.105', '', '', '', '']); assert.notEqual(at(0.105)[5], '0');
    assert.deepEqual(at(0.135), ['0.135', IC.toPrecision(7), V.toPrecision(7), (IC * V).toPrecision(7), '1', '0']);
    const sum = (rows, f) => rows.reduce((s, r) => s + f(r), 0);
    // the first point has no voltage yet: no value in the file, counted in the totals as its neighbour
    near(sum(one.rows, r => +r[1]) / SPS, Q - IA / SPS, 'CSV of every sample: charge', 1e-6); near(sum(one.rows, r => +r[3]) / SPS, (Q - IA / SPS) * V, 'CSV of every sample: energy', 1e-6);
    assert.equal(one.rows.filter(r => r[1] === '').length, 4001, 'lines without a value: the hole and the first point');
    // 4. Export, CSV of 1 ms blocks
    const avg = await exportCsv(id, 'CSV, averaged');
    assert.equal(avg.head, 'Time s,Current mean A,Current min A,Current max A,Voltage mean V,Voltage min V,Voltage max V,Power mean W,Range,Samples,Lost,Skipped,Not measured,Gap');
    near(sum(avg.rows, r => +r[1] * +r[9]) / SPS, Q - IA / SPS, 'CSV of blocks: charge', 1e-6); near(sum(avg.rows, r => +r[7] * +r[9]) / SPS, (Q - IA / SPS) * V, 'CSV of blocks: energy', 1e-6);
    assert.equal(sum(avg.rows, r => +r[9]), w.n, 'CSV of blocks: samples'); assert.equal(sum(avg.rows, r => +r[10]), 4000, 'CSV of blocks: lost');
    const blk = s => avg.rows.find(r => r[0] === String(s));
    assert.deepEqual(blk(0.025).slice(1, 4), [IA, IA, IA].map(x => x.toPrecision(7))); assert.equal(blk(0.075)[8], '2'); assert.deepEqual(blk(0.105).slice(9, 11), ['0', '400']);
    // 5. Downsample to 1000 a second: the same charge and energy
    await downsampleTab(id, 1000); await wait(100);
    const dt = tabs.value.at(-1), d = statsFor(dt.id, dt.cap.t0, dt.cap.t1);
    assert.equal(dt.cap.rate, 1000); near(d.q, Q, 'downsample: charge'); near(d.e, Q * V, 'downsample: energy'); assert.equal(d.lost, 4000); assert.equal(d.n, w.n);
    // 6. recorded as means of 1 ms, saved, opened again
    const mc = await captureFromBlob('means', await record(1000)), mid = addTab(mc), m = statsFor(mid, mc.t0, mc.t1);
    assert.ok(mc.means && !mc.source, 'a file of means');
    near(m.q, Q, 'means: charge'); near(m.e, Q * V, 'means: energy'); assert.equal(m.lost, 4000); assert.equal(m.n, w.n); assert.equal(mc.counters[4], 8000);
    near(mc.totals[5], Q, 'means: charge in the totals'); near(mc.totals[6], Q * V, 'means: energy in the totals');
    near(m.a[2], IB, 'means: highest', 1e-7); near(m.a[1], IA, 'means: lowest', 1e-7);
  } finally { URL.createObjectURL = real; document.createElement = make; }
});
