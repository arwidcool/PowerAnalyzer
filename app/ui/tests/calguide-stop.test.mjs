// The window of the guided calibration is closed while the page takes the result of a finished part, or begins the next: after the ABOR
// nothing starts on the unit any more.
import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import { FIRST_CHOICE, Guide } from '../src/state/calguide.ts';
import { demoLink } from '../src/link/demo.ts';
import { demoTrue } from '../src/link/democal.ts';
after(() => { setTimeout(() => process.exit(), 50); });
const wait = ms => new Promise(r => setTimeout(r, ms));

for (const at of ['APPL', 'POIN? 1', 'POIN? 10', 'STAR VOLT,CHEC']) test(`closed at ${at}`, async () => {
  const link = demoLink('?calspeed=60'), sent = []; let closed = null;
  const g = new Guide(async l => {
    const w = l.replace('CAL:GUID:', ''); if (w !== 'STAT?') sent.push(w);
    if (w === at && !closed) closed = wait(0).then(() => g.stop());
    await wait(2); // the way to the unit and back
    return link.scpi(l);
  }, 0.01);
  await g.begin({ ...FIRST_CHOICE, steps: ['VOLT'] }, null);
  for (let i = 0; i < 4000 && !closed; i++) {
    const s = g.stat.value;
    if (s?.state === 'WIRE') await g.wired(); else if (s?.state === 'TEST' || s?.state === 'READ') await g.give(demoTrue().v, 1e-9).catch(() => {}); else await wait(5);
  }
  assert.ok(closed, 'never there'); await closed; await wait(300);
  const end = sent.slice(sent.indexOf('ABOR')); link.close();
  assert.ok(!end.some(l => l.startsWith('STAR') || l === 'NEXT'), `sent after the end: ${end.join(', ')}`);
});
