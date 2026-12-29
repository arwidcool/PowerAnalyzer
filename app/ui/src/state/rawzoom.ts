// Zoomed in, a recording shows every raw sample (hard rule). Its rows are blocks of samples once it is longer than 5 s, so
// the visible part is read again from its raw bytes, by the lab worker, and takes the place of the rows in the plot.
import { signal } from '@preact/signals';
import { runLab } from '@/engine/lab/client';
import type { MathOut } from '@/engine/lab/protocol';
import type { Bins } from '@/engine/live/detail';
import type { Capture, Tab } from './capture';
import { compile } from './formula';
import { capKey } from './lab';
import { lay, type Drawing } from './lay';
import { SPS } from './stream';
import { rawBins, rawSpan } from './rawspan';

/** Counts up when samples were read: the plot draws again. */
export const rawRev = signal(0);
interface Read { key: string; cap: Capture; n: number; bins: Bins }
let have: Read | null = null, asked = '', timer = 0, stop = () => {};
let progs: Float64Array[] | null = null;
const WAIT_MS = 60;

/** Puts the raw samples of the view into `w`, or asks for them. While the view moves the rows stand in. */
export function layRaw(tab: Tab, t0: number, t1: number, n: number, w: Drawing) {
  const cap = tab.cap, s = cap.source && cap.rate < SPS ? rawSpan(t0, t1, n, SPS / cap.rate) : null;
  if (!s) return;
  const key = `${tab.id}|${capKey(cap)}|${s.b0}|${s.n}|${s.per}`;
  if (have?.cap === cap && have.bins.per <= s.per && have.bins.b0 * have.bins.per <= s.b0 * s.per && (have.bins.b0 + have.bins.n) * have.bins.per >= (s.b0 + s.n) * s.per) { lay(have.bins, t0 * SPS, (t1 - t0) * SPS / n, n, w); return; }
  if (key === asked) return;
  asked = key; clearTimeout(timer); stop();
  timer = window.setTimeout(() => {
    progs ??= ['I', 'V', 'P'].map(x => compile(x).prog);
    const lo = s.b0 * s.per, hi = (s.b0 + s.n) * s.per;
    const job = runLab({ what: 'math', progs, cols: s.n, lo, hi, ahead: 0, dt: 1 / SPS, src: { kind: 'file', blob: cap.source!, key: capKey(cap), shift: Math.round(cap.shift * SPS), near: cap.placeBefore(lo) } });
    stop = job.stop;
    job.done.then(o => {
      if (!o?.math || asked !== key) return;
      have = { key, cap, n, bins: rawBins(o.math as MathOut[], s, cap) }; rawRev.value++;
    }, () => { if (asked === key) asked = ''; });
  }, WAIT_MS);
}
