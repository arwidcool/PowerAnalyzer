// The pulse search of the live view, off the main thread: with thousands of pulses it took 70 ms twice a second, five frames each time.
import { buffersOf } from './pulsebuf';
import { packPulses, searchPulses, type Grouped, type PulseRows, type Search } from './pulses';
export type PulseJob = { id: number; o: Search; rows: Omit<PulseRows, 'cov'>; cover: ArrayLike<number> };
/** `rows`, `cover`: those of the job, handed back. */
export type PulseGot = { id: number; rows: PulseJob['rows']; cover: PulseJob['cover']; gave: number | null; level: number | null; pulses: Float64Array; sums: [number, number, number, number, number]; grouped: Grouped };
export type PulseOut = { id: number; error: string } | PulseGot;
self.onmessage = (e: MessageEvent<PulseJob>) => {
  const { id, o, rows, cover } = e.data, w = self as unknown as Worker;
  try {
    const s = searchPulses({ ...rows, cov: i => cover[i] }, 0, rows.n, o), f = s.found, pulses = packPulses(f.pulses);
    w.postMessage({ id, rows, cover, gave: s.gave, level: s.level, pulses, sums: [f.q, f.t, f.lost, f.restQ, f.restT], grouped: s.grouped } satisfies PulseOut, [pulses.buffer, ...buffersOf(rows, cover)]);
  } catch (x) { w.postMessage({ id, error: (x as Error).message } satisfies PulseOut); }
};
