// The stream's socket on a thread of its own (rx.worker.ts), or here when no worker can start.
import RxWorker from './rx.worker.ts?worker&inline';
import { plainSocket, type StreamSocket } from '@/link/device';
import type { Pause } from '@/state/losswatch';

/** Told of every long pause of the reader (state/losswatch.ts). */
export const reader: { paused: (p: Pause) => void } = { paused() {} };

export function rxSocket(url: string): StreamSocket {
  let w: Worker;
  try { w = new RxWorker({ name: 'poweranalyzer-stream' }); } catch { return plainSocket(url); }
  const s: StreamSocket = { onopen: null, onerror: null, onmessage: null, onlost: null, close() { w.postMessage('close'); setTimeout(() => w.terminate(), 1000); } };
  w.onmessage = e => { if (e.data === 'open') s.onopen?.(e); else if (e.data === 'error') s.onerror?.(e); else if (e.data === 'lost') s.onlost?.(); else if (Array.isArray(e.data)) for (const data of e.data as ArrayBuffer[]) s.onmessage?.({ data } as MessageEvent); else reader.paused(e.data); };
  w.onerror = e => s.onerror?.(e);
  w.postMessage(url);
  return s;
}
