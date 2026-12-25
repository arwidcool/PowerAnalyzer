// Steps from a file or a recording, off the main thread (seqfit.ts).
import { drawVolts, fitVolts, FLOOR, FLOOR_FILE, pointVolts, readVolts, type Fit, type Volts } from './seqfit';
export type FitJob = { n: number; limit: number } & ({ text: string; held: boolean; maxV: number } | { volts: Volts });
export type FitOut = { n: number; error: string } | { n: number; fit: Fit; draw: { mn: Float64Array; mx: Float64Array }; points: number };
self.onmessage = (e: MessageEvent<FitJob>) => {
  const j = e.data, post = (o: FitOut) => (self as unknown as Worker).postMessage(o);
  try {
    let v: Volts, points = 0;
    if ('text' in j) { const r = readVolts(j.text, j.maxV); if (typeof r === 'string') { post({ n: j.n, error: r }); return; } points = r.t.length; v = pointVolts(r, j.held); } else v = j.volts;
    post({ n: j.n, fit: fitVolts(v, j.limit, 256, 'text' in j ? FLOOR_FILE : FLOOR), draw: drawVolts(v), points });
  } catch (x) { post({ n: j.n, error: (x as Error).message }); }
};
