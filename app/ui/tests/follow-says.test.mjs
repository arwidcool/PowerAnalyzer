// What the app says of a recording and of the live stream beside the figures: the correction in a CSV, and how many samples.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, fire, find, settle } from './dom.mjs';
import { built, state } from './app.mjs';
import { frame } from './follow-frames.mjs';

globalThis.MutationObserver ??= class { observe() {} disconnect() {} };
const need = { skip: !built && 'wasm pkg not built', timeout: 60_000 };
const wait = (ms = 30) => new Promise(r => setTimeout(r, ms));

async function exported() {
  await state();
  const { captureFromBlob } = await import('../src/state/recedit.ts');
  const { addTab, activeTab, MAGIC } = await import('../src/state/capture.ts');
  const { Dialogs } = await import('../src/shell/Dialogs.tsx?real');
  const { openDialog, dialog } = await import('../src/state/ui.ts');
  // 20 packets of a unit that sends no correction: LOW, a steady 4.954924489 V
  const parts = Array.from({ length: 20 }, (_, s) => frame({ seq: s, first: s * 1000, n: 1000, sps: 800_000, flags: 0x10, ch: k => (k % 2 ? 3 : 0), code: k => (k % 2 ? 20000 : 21000) }));
  const cap = await captureFromBlob('plain', new Blob([MAGIC + JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2027-01-01T00:00:00.000Z', setV: 5, limitA: 1 }) + '\n', ...parts]));
  const id = addTab(cap), saved = [], real = window.showSaveFilePicker;
  window.showSaveFilePicker = async () => ({ name: 'x.csv', createWritable: async () => ({ write: async b => void saved.push(b), close: async () => {} }) });
  try {
    activeTab.value = id; openDialog('export');
    const root = await draw(Dialogs);
    fire(find(root, e => e.getAttribute('role') === 'radio' && e.textContent.includes('CSV, averaged'))[0], 'click'); await settle();
    fire(find(root, e => e.localName === 'button' && e.textContent === 'Whole record')[0], 'click'); await settle();
    fire(find(root, e => e.localName === 'button' && e.getAttribute('data-primary') !== null)[0], 'click');
    for (let i = 0; i < 200 && (dialog.value || !saved.length); i++) await wait(50);
    root.remove();
  } finally { window.showSaveFilePicker = real; }
  assert.equal(saved.length, 1, 'no file');
  return { cap, lines: (await saved[0].text()).split('\n') };
}
let made; const once = () => (made ??= exported());

test('a recording without the correction of the unit: the CSV does not say "Correction: On"', need, async () => {
  const { cap, lines } = await once();
  assert.equal(cap.uncorrected, true, 'Recording info says Uncorrected');
  const said = lines.find(l => l.startsWith('# Correction:'));
  assert.ok(said && !/: On/.test(said), said);
});

test('the number of samples is that of the current, 400,000 a second, with the order of four currents and one voltage too', need, async () => {
  await state();
  const { captureFromBlob } = await import('../src/state/recedit.ts'), { addTab, MAGIC } = await import('../src/state/capture.ts');
  const { Downsample } = await import('../src/shell/Downsample.tsx?real'), { downFor } = await import('../src/state/arcui.ts');
  const { EventsTab } = await import('../src/shell/Readouts.tsx?real'), { start, disconnect, link, linkError } = await import('../src/state/stream.ts');
  const parts = Array.from({ length: 300 }, (_, s) => frame({ seq: s, first: s * 1000, n: 1000, sps: 1_000_000, flags: 0x10, ch: k => (k % 5 === 4 ? 3 : 0), code: k => (k % 5 === 4 ? 20000 : 21000) }));
  const cap = await captureFromBlob('new order', new Blob([MAGIC + JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2027-01-01T00:00:00.000Z', setV: 5, limitA: 1 }) + '\n', ...parts]));
  assert.ok(Math.abs(cap.totals[9] - 120_000) < 50, `${cap.totals[9]} of 0.3 s`);
  downFor.value = addTab(cap); const pop = await draw(Downsample);
  assert.match(document.body.textContent + pop.textContent, /119,9\d\d samples|120,0\d\d samples/); pop.remove(); downFor.value = null;
  try {
    const { activeTab } = await import('../src/state/capture.ts'); activeTab.value = 0;
    Object.defineProperty(document, 'baseURI', { configurable: true, value: 'http://localhost/' });
    assert.ok(await start('demo'), linkError.value); await wait(1500);
    // The demo sends as many of each, so the counters of the unit's order are put in its place: 0.3 s.
    const { sinks } = await import('../src/engine/live/client.ts'), real = sinks.rows; sinks.rows = () => {};
    const tot = new Float64Array(16), cnt = new Float64Array(11); tot[9] = 120_000; cnt[7] = 300_000;
    real({ id: link.value.id, n: 0, rows: new Float64Array(0), tot, cnt, unc: true, rawFrom: 0, rawKept: null, loss: null, pauses: null, bytes: 1, v: 0, vn: 0, vt: null, vy: null, prev: null });
    await wait(300);
    const ev = await draw(EventsTab), text = ev.textContent; ev.remove(); sinks.rows = real;
    assert.match(text, /Samples120,000/);
  } finally { disconnect(); }
});

test('a steady voltage: no lowest above the mean, in the blocks of a CSV and in the figures of a span', { skip: !built && 'wasm pkg not built', timeout: 60_000 }, async () => {
  await state();
  const { captureFromBlob } = await import('../src/state/recedit.ts'), { frame } = await import('./follow-frames.mjs');
  // 4.954924489 V: in 32 bits it was 4.954924583, over its own mean and another last digit in the file
  const parts = Array.from({ length: 20 }, (_, s) => frame({ seq: s, first: s * 1000, n: 1000, sps: 800_000, ch: k => (k % 2 ? 3 : 0), code: k => (k % 2 ? 20000 : 21000) }));
  const c = await captureFromBlob('x', new Blob(['PACAP1\n{}\n', ...parts]));
  const s = c.cols(c.t0, c.t1, 1).stats;
  for (const [what, [mean, lo, hi]] of [['current', s.a], ['voltage', s.v], ['a row', [c.v[9], c.vmin[9], c.vmax[9]]]])
    assert.ok(lo.toPrecision(12) === mean.toPrecision(12) && hi.toPrecision(12) === mean.toPrecision(12), `${what}: ${mean}, ${lo} to ${hi}`);
});
