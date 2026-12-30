// Every raw sample of a part of a recording, in order, read from its .pacap file again: the rows of a long recording
// hold several samples each. The same engine reads it, from the start of the file, so the values are the plot's.
import { loadEngine } from '@/engine/wasm';
import { breather } from '@/engine/hist';
import { Avg, ROW } from '@/engine/types';
import { alone } from '@/engine/alone';
import { Capture } from './capture';
import { SPS } from './stream';

/** `plain`: the current as measured, without the correction. `on` gets a capture with the next rows, one sample each, all inside [t0, t1]. False from it: stop. `say`: the share read. */
export async function eachSample(cap: Capture, t0: number, t1: number, on: (c: Capture) => Promise<boolean>, say: (share: number) => void, plain = false): Promise<void> {
  const src = cap.source; if (!src) throw new Error('No raw samples.');
  const eng = await loadEngine(), rest = breather(), made: Float64Array[] = [];
  const proc = alone(new eng.Processor(SPS, Avg.Mean, 10, Avg.Off)); proc.setPlain(plain);
  const read = new Capture(cap.name, proc, SPS), part = new Capture(cap.name, new eng.Processor(10, Avg.Mean, 10, Avg.Off), SPS);
  part.shift = cap.shift;
  const half = 0.5 / SPS;
  read.out = { n: 0, t0: 0, t1: 0, take(rows, k) {
    let a = 0, b = k;
    while (a < b && rows[a * ROW] / SPS + cap.shift < t0 - half) a++;
    while (b > a && rows[(b - 1) * ROW] / SPS + cap.shift > t1 + half) b--;
    if (b > a) made.push(rows.slice(a * ROW, b * ROW));
  } };
  const give = async () => {
    for (const r of made) { part.n = 0; part.addRows(r, r.length / ROW); if (!(await on(part))) return false; }
    made.length = 0;
    return true;
  };
  const r = src.stream().getReader();
  let fed = 0;
  try {
    for (;;) {
      const { done, value } = await r.read();
      if (done) { read.end(); await give(); return; }
      for (let i = 0; i < value.length; i += 32768) {
        read.push(value.subarray(i, i + 32768));
        if (!(await give()) || read.t1 + cap.shift > t1 + half) return;
        await rest();
      }
      say((fed += value.length) / src.size);
    }
  } finally { void r.cancel().catch(() => {}); }
}
