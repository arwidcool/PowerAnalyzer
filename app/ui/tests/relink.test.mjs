// The link opened again. The same unit: its time goes on, and so do the marks. Another unit: its time starts at 0, and an armed trigger waits in that.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

const ms = n => new Promise(r => setTimeout(r, n));
test('marks and trigger over a new link', { skip: !built && 'wasm pkg not built', timeout: 30_000 }, async () => {
  await state();
  const { start, disconnect, nowS, link } = await import('../src/state/stream.ts');
  const { marks, startMarks } = await import('../src/state/marks.ts');
  const { arm, setTrig, trigPort, trigState } = await import('../src/state/trigger.ts');
  const { sels, mainSel, saveMain } = await import('../src/state/sel.ts');
  const { unit } = await import('../src/state/unit.ts'), { outLog } = await import('../src/state/outlog.ts');
  startMarks();
  try {
    assert.ok(await start('demo')); await ms(1200);
    marks.value = [{ id: 1, tab: 0, t: nowS() - 0.5, text: 'boot' }];
    mainSel.value = { tab: 0, t0: nowS() - 0.6, t1: nowS() - 0.4, o: nowS() - 0.6 }; saveMain();
    for (const o of [true, false, true]) { unit.value = { ...unit.value, output: o }; await ms(100); }
    const off = JSON.stringify(outLog.spans(0, 60)); assert.match(off, /^\[\[[\d.]+,[\d.]+\]\]$/);
    setTrig({ src: 'X', kind: 'edge', mode: 'single', holdoff: 0 }); arm();
    const was = nowS();
    assert.ok(await start('demo')); await ms(300);
    assert.ok(link.value.kept && nowS() > was, 'the same unit goes on');
    assert.deepEqual(marks.value.map(m => m.text), ['boot'], 'its marks stay'); assert.equal(sels.value.length, 1, 'its selections stay');
    unit.value = { ...unit.value, output: null }; unit.value = { ...unit.value, output: true };
    assert.equal(JSON.stringify(outLog.spans(0, 60)), off, 'and when its output was off');
    location.host = 'another'; // the core tells units by kind and address
    assert.ok(await start('demo')); await ms(300);
    assert.ok(!link.value.kept && nowS() < was, 'another one starts at 0');
    assert.deepEqual(marks.value, [], 'its marks are its own'); assert.deepEqual([sels.value.length, mainSel.value], [0, null], 'its selections are its own');
    unit.value = { ...unit.value, output: null }; assert.equal(outLog.spans(0, 60), undefined, 'when it was off is its own');
    assert.equal(trigState.value, 'armed');
    trigPort(nowS());
    assert.equal(trigState.value, 'catching', 'the trigger waits for a time that does not come');
  } finally { disconnect(); }
});
