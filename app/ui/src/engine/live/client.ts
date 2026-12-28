// The window's side of the live core: starts the worker, or runs the same core in the window when a worker cannot
// start (BetterSPICE engine/live/client.ts).
import LiveWorker from './live.worker.ts?worker&inline';
import type { Hist } from '../hist';
import type { Batch, FromCore, SpanFig, ToCore } from './protocol';
import type { Bins, Want } from './detail';

const WASM = Object.values(import.meta.glob('../wasm/pkg/*.wasm', { query: '?url', import: 'default', eager: true }) as Record<string, string>)[0] ?? '';
const wasmUrl = () => new URL(WASM, document.baseURI).href;

export let mode: 'worker' | 'inline' = 'worker';
let worker: Worker | null = null, core: Promise<{ handle(m: ToCore): void }> | null = null, alive = false;
let ids = 0, asks = 0;
const opening = new Map<number, { res: (o: { where: string; kept: boolean }) => void; rej: (e: Error) => void }>();
const waiting = new Map<number, { id: number; res: (v: any) => void; rej: (e: Error) => void }>();
/** Who takes the rows and the raw bytes: state/stream.ts. */
export const sinks: { rows: (b: Batch) => void; raw: (id: number, b: Uint8Array) => void; lost: (id: number) => void; changed: (id: number) => void; restart: () => void } = { rows() {}, raw() {}, lost() {}, changed() {}, restart() {} };

function take(m: FromCore) {
  alive = true;
  if (m.k === 'rows') { sinks.rows(m); return; }
  if (m.k === 'raw') { sinks.raw(m.id, m.b); return; }
  if (m.k === 'lost') { sinks.lost(m.id); return; }
  if (m.k === 'changed') { sinks.changed(m.id); return; }
  if (m.k === 'opened' || m.k === 'failed') {
    const o = opening.get(m.id); opening.delete(m.id);
    if (m.k === 'opened') o?.res(m); else o?.rej(new Error(m.error));
    return;
  }
  const w = waiting.get(m.n); waiting.delete(m.n);
  if (m.k === 'cut' || m.k === 'bins' || m.k === 'edge') w?.res(m);
  else if (m.k === 'span') w?.res(m.fig);
  else if (m.k === 'seq' || m.k === 'place') w?.res(m.t);
  else if (m.error !== undefined) w?.rej(Object.assign(new Error(m.error), m.k === 'answer' && m.code !== undefined ? { code: m.code } : {}));
  else w?.res(m.k === 'answer' ? m.text : m.h);
}

function inline() {
  mode = 'inline'; worker = null;
  core = import('./core').then(({ LiveCore }) => new LiveCore(m => setTimeout(() => take(m), 0)));
}
function boot() {
  if (worker || core) return;
  try {
    const w = worker = new LiveWorker({ name: 'poweranalyzer-live' });
    w.onmessage = (e: MessageEvent<FromCore>) => take(e.data);
    w.onerror = (e: ErrorEvent) => {
      console.error('Live worker failed. Running in the window:', e.message || e);
      if (worker !== w) return;
      w.terminate(); inline();
      const gone = new Error('Link lost.');
      for (const x of opening.values()) x.rej(gone); opening.clear();
      for (const x of waiting.values()) x.rej(gone); waiting.clear();
      sinks.restart();
    };
  } catch (e) { console.error('Live worker cannot start. Running in the window:', e); inline(); }
}
export function send(m: ToCore, transfer: Transferable[] = []) {
  boot();
  if (worker) worker.postMessage(m, transfer); else void core!.then(c => c.handle(m)).catch(e => console.error('Live core:', e));
}
export const workerAlive = () => alive;

/** Open a link in the core. Resolves with its number and where it leads. */
export function openCore(kind: 'demo' | 'device' | 'bytes', host = '', wait?: number): Promise<{ id: number; where: string; kept: boolean }> {
  const id = ++ids;
  return new Promise((res, rej) => { opening.set(id, { res: o => res({ id, where: o.where, kept: o.kept }), rej }); send({ k: 'open', id, kind, host, search: location.search, wasm: wasmUrl(), wait }); });
}
export const closeCore = (id: number) => { if (id === ids) send({ k: 'close' }); };
function ask<T>(id: number, make: (n: number) => ToCore): Promise<T> {
  const n = ++asks;
  return new Promise((res, rej) => { waiting.set(n, { id, res, rej }); send(make(n)); });
}
export const askScpi = (id: number, line: string) => ask<string>(id, n => ({ k: 'scpi', id, n, line }));
/** The raw stream bytes that cover t0 to t1 (seconds), and the stream time of the first frame in them. */
export const rawCut = (t0: number, t1: number) => ask<{ parts: Uint8Array[]; at: number }>(ids, n => ({ k: 'cut', n, t0, t1 }));
/** Stream time (seconds) of the frame with this number, NaN once too old. */
export const seqAt = (seq: number) => ask<number>(ids, n => ({ k: 'seq', n, seq }));
/** Stream times of sample numbers of the unit, NaN for one that is not here. */
export const placeAt = (run: number, at: number[]) => ask<number[]>(ids, n => ({ k: 'place', n, run, at }));
/** The drawn points of a span from its raw samples, and the figures over every sample of one. Null: gone. */
export const coreBins = (w: Want & { ahead?: boolean }) => ask<{ bins: Bins | null; late: boolean; failed?: boolean }>(ids, n => ({ k: 'bins', n, ...w }));
export const coreSpan = (t0: number, t1: number) => ask<SpanFig | null>(ids, n => ({ k: 'span', n, t0, t1 }));
export const coreEdge = (t: number, tol: number) => ask<{ t: number | null; gone: boolean }>(ids, n => ({ k: 'edge', n, t, tol }));
/** Raw samples of t0 to t1 counted in the core, null when it holds none. */
export const coreHist = (t0: number, t1: number) => ask<Hist | null>(ids, n => ({ k: 'hist', n, t0, t1 }));
