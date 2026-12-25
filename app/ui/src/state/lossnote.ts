// Samples lost on the network in the notices (mockup 54), said once and then at most every 10 s. Samples the unit
// skips while it sets the voltage have their own count in the status bar.
import { effect, untracked } from '@preact/signals';
import { counters, link } from './stream';
import { rec } from './record';
import { showToast } from './ui';
import { LossWatch } from './losswatch';

const watch = new LossWatch();
effect(() => {
  const c = counters.value;
  untracked(() => {
    if (!link.peek()) return;
    const n = watch.add(c.lost, performance.now());
    if (n) showToast(`${n.toLocaleString('en')} ${n === 1 ? 'sample' : 'samples'} lost`, 4000, { kind: 'warn', detail: rec.peek() ? `Recording ${rec.peek()!.name}.` : 'Left out of every figure.' });
  });
});
