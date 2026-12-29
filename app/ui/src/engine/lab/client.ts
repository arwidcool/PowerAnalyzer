// The window's side of the lab worker. The worker starts with the first job and ends IDLE_MS after the last tab that
// uses it closed.
import LabWorker from './lab.worker.ts?worker&inline';
import { aloneHere } from '../alone';
import type { FromLab, Job, LabOut, ToLab } from './protocol';

const WASM = Object.values(import.meta.glob('../wasm/pkg/*.wasm', { query: '?url', import: 'default', eager: true }) as Record<string, string>)[0] ?? '';
const IDLE_MS = 20_000;
let worker: Worker | null = null, jobs = 0, users = 0, idle = 0;
const waiting = new Map<number, { res: (o: LabOut | null) => void; rej: (e: Error) => void; part?: (f: number) => void }>();

/** The live samples the worker keeps for a view that stands still, seconds: it can be counted again after the live
 *  stream has dropped them. */
let held: [number, number] | null = null;
export const noteHeld = (a: number, b: number) => { held = [a, b]; };
/** True when it keeps t0 to t1. */
export const hasHeld = (t0: number, t1: number) => !!worker && !!held && t0 >= held[0] - 1e-9 && t1 <= held[1] + 1e-9;
export const dropHeld = () => { held = null; };

function boot(): Worker {
  if (worker) return worker;
  const w = worker = new LabWorker({ name: 'poweranalyzer-lab' });
  w.onmessage = (e: MessageEvent<FromLab>) => {
    const m = e.data, j = waiting.get(m.n); if (!j) return;
    if (m.k === 'part') { j.part?.(m.f); return; }
    waiting.delete(m.n);
    if (m.k === 'done') j.res(m.out); else if (m.error) j.rej(new Error(m.error)); else j.res(null);
  };
  w.onerror = e => { if (worker === w) end(new Error(e.message || 'The worker stopped.')); };
  return w;
}
function end(why: Error | null) {
  worker?.terminate(); worker = null; held = null;
  for (const j of waiting.values()) if (why) j.rej(why); else j.res(null);
  waiting.clear();
}

/** Runs a job. Null when it was stopped. */
export function runLab(job: Job, part?: (f: number) => void): { done: Promise<LabOut | null>; stop: () => void } {
  const n = ++jobs, src = job.src;
  const give: Transferable[] = src.kind === 'stream' ? src.parts.map(p => p.buffer) : src.kind === 'rows' ? src.parts.flatMap(p => [p.t.buffer, p.i.buffer, p.v.buffer, p.p.buffer, p.gap.buffer, p.range.buffer, p.ic.buffer, p.pc.buffer]) : [];
  const done = new Promise<LabOut | null>((res, rej) => {
    waiting.set(n, { res, rej, part });
    try { boot().postMessage({ k: 'run', n, wasm: new URL(WASM, document.baseURI).href, job: { ...job, alone: aloneHere() } } satisfies ToLab, give); } catch (e) { waiting.delete(n); rej(e as Error); }
  });
  return { done, stop: () => { if (waiting.has(n)) worker?.postMessage({ k: 'stop', n } satisfies ToLab); } };
}

/** A tab that uses the worker opens; the function returned closes it. */
export function useLab(): () => void {
  users++; clearTimeout(idle);
  return () => { if (--users === 0) idle = window.setTimeout(() => end(null), IDLE_MS); };
}
