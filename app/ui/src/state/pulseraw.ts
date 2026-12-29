// Reads the raw samples of pulses for their overlay: the live stream's from the bytes the page keeps (as a zoom of the
// plot does), a recording's from its file.
import { coreBins } from '@/engine/live/client';
import { runLab } from '@/engine/lab/client';
import type { MathOut } from '@/engine/lab/protocol';
import { Avg } from '@/engine/types';
import { tabs } from './capture';
import { compile } from './formula';
import { capKey } from './lab';
import { SPS } from './stream';
import { cutPulse, readSpans } from './overlaytrace';
import type { Pulse } from './pulses';

const wait = (ms: number) => new Promise(r => setTimeout(r, ms));
let amps: Float64Array[] | null = null;

/** Calls `got` with each pulse's samples as they are read, null where they are gone. Stops when `on` is false. */
export async function readPulses(tab: number, list: Pulse[], rowDur: number, level: number, got: (p: Pulse, v: Float64Array | null) => void, on: () => boolean): Promise<void> {
  const cap = tab ? tabs.peek().find(t => t.id === tab)?.cap : null;
  for (const s of readSpans(list, 3 * rowDur)) {
    let y: Float64Array | null = null, b0 = 0, from = 0;
    if (!tab) {
      // Read ahead: it gives way to what the plot asks for, so it is asked again until it is answered.
      for (let k = 0; k < 40 && on(); k++) {
        const r = await coreBins({ t0: s.t0, t1: s.t1, per: 1, rate: SPS, avg: Avg.Off, ahead: true }).catch(() => null);
        if (r?.bins) { y = r.bins.y; b0 = r.bins.b0; from = r.bins.from; break; }
        if (r && !r.late) break; // gone
        await wait(50);
      }
    } else if (cap?.source) {
      amps ??= ['I', 'V', 'P'].map(x => compile(x).prog);
      const lo = Math.floor(s.t0 * SPS), hi = Math.floor(s.t1 * SPS) + 1;
      const o = await runLab({ what: 'math', progs: amps, cols: hi - lo, lo, hi, ahead: 0, dt: 1 / SPS, src: { kind: 'file', blob: cap.source, key: capKey(cap), shift: Math.round(cap.shift * SPS), near: cap.placeBefore(lo) } }).done.catch(() => null);
      const i = (o?.math as MathOut[] | undefined)?.[0];
      if (i) { y = new Float64Array((hi - lo) * 6); for (let k = 0; k < hi - lo; k++) y[k * 6 + 1] = i.mx[k]; b0 = lo; from = s.t0; }
    }
    if (!on()) return;
    for (const p of s.list) got(p, y && p.t0 >= from - rowDur ? cutPulse(y, b0, p, rowDur, level) : null);
  }
}
