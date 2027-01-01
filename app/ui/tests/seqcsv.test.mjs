// A sequence file that cannot run says what is wrong with it, and the steps in the editor stay.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import './dom.mjs';
import { built, state } from './app.mjs';

test('negative times, over 10 h and over 256 steps are refused', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { loadSequence } = await import('../src/shell/Sequence.tsx?real');
  const ui = await import('../src/state/ui.ts');
  const head = 'Shape,Voltage V,Current limit A,Ramp s,Hold s,Record,Stop if over A\n', ok = 'Step,3,0.1,0,1,0,\n';
  const said = t => { loadSequence(head + t); return ui.toasts.value.at(-1)?.text ?? ''; };
  const kept = () => JSON.parse(localStorage.getItem('pa.sequence')).steps.length;
  assert.match(said(ok + ok), /2 steps read/); assert.equal(kept(), 2);
  assert.match(said(ok + 'Step,3,0.1,0,-1,0,\n'), /Line 3: negative time\./);
  assert.match(said('Ramp,3,0.1,-0.5,1,0,\n'), /Line 2: negative time\./);
  assert.match(said('Step,3,0.1,0,36001,0,\n'), /Line 2: over 10 h\./);
  assert.match(said(ok.repeat(257)), /257 steps\. The unit takes 256\./);
  assert.equal(kept(), 2, 'the steps of before stay');
  assert.match(said(ok.repeat(256)), /256 steps read/);
});
