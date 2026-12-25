// The worker of the Math, Measure and Spectrum tabs. Jobs run one after the other.
import { loadEngine } from '../wasm';
import { runJob, Stopped } from './core';
import type { FromLab, LabModule, ToLab } from './protocol';

const me = self as unknown as { postMessage(m: FromLab): void; onmessage: ((e: MessageEvent<ToLab>) => void) | null };
const stopped = new Set<number>();
let queue = Promise.resolve();

me.onmessage = e => {
  const m = e.data;
  if (m.k === 'stop') { stopped.add(m.n); return; }
  queue = queue.then(async () => {
    let since = performance.now();
    const rest = async () => {
      if (performance.now() - since > 25) { await new Promise(r => setTimeout(r, 0)); since = performance.now(); }
      if (stopped.has(m.n)) throw new Stopped();
    };
    try {
      const out = await runJob(await loadEngine(m.wasm) as unknown as LabModule, m.job, rest, f => me.postMessage({ k: 'part', n: m.n, f }));
      me.postMessage({ k: 'done', n: m.n, out });
    } catch (x) { me.postMessage({ k: 'failed', n: m.n, error: x instanceof Stopped ? '' : (x as Error).message || String(x) }); }
    stopped.delete(m.n);
  });
};
