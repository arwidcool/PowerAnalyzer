// Rate and averaging of the plot of a recording: the picks of the live plot, one setting for both (owner 12-27: 1:1).
// Only the drawing changes. Means and extremes come from the recording's rows where those are fine enough, else from its raw
// samples. A span too long to read again shows the rows, never made up points.
import { envelope } from './peakmath';
import { Avg } from '@/engine/types';
import { loadEngine } from '@/engine/wasm';
import { readBins, type Bins } from '@/engine/live/detail';
import { AGG } from '@/engine/lab/protocol';
import { readHead, type Tab } from './capture';
import { lay, type Drawing } from './lay';
import { layRaw, rawRev } from './rawzoom';
import { rowBins } from './rowbins';
import { SPS, liveAvg, liveRate } from './stream';

/** Read again at most this long a span, seconds: about 50 MB. */
const READ_MAX = 20, WAIT_MS = 60, WARM_ROWS = 20_000;
let have: { key: string; bins: Bins } | null = null, asked = '', timer = 0;

/** The drawing of the view at the picked rate, over what `w` holds already: the lowest and highest raw sample of each
 *  column. Where the columns hold enough of those, current and power keep them. Says which traces show means. */
export function layPicked(tab: Tab, t0: number, t1: number, n: number, w: Drawing): { amps: boolean; volts: boolean } {
  const e = envelope(t1 - t0, n, liveRate.value, liveAvg.value, SPS / tab.cap.rate), means = e.rate < SPS && e.avg !== Avg.MinMax;
  const keep = e.rows ? [w.amps, w.watts].map(c => [c, c.mn.slice(), c.mx.slice()] as const) : [];
  layAt(tab, t0, t1, n, w, e.rate, e.avg);
  for (const [c, mn, mx] of keep) { c.mn.set(mn); c.mx.set(mx); }
  return { amps: means && !e.rows, volts: means };
}
function layAt(tab: Tab, t0: number, t1: number, n: number, w: Drawing, rate: number, avg: number) {
  const cap = tab.cap;
  if (rate >= SPS) { layRaw(tab, t0, t1, n, w); return; }
  const per = SPS / rate, a = t0 * SPS, col = (t1 - t0) * SPS / n;
  if (per >= SPS / cap.rate - 1e-6 || !cap.source || t1 - t0 > READ_MAX) { lay(rowBins(cap, t0, t1, Math.max(per, SPS / cap.rate), avg === Avg.MinMax), a, col, n, w); return; }
  const key = `${tab.id}|${t0}|${t1}|${rate}|${avg}`;
  if (have?.key === key) { lay(have.bins, a, col, n, w); return; }
  lay(rowBins(cap, t0, t1, SPS / cap.rate, avg === Avg.MinMax), a, col, n, w); // until the samples are read
  if (asked === key) return;
  asked = key; clearTimeout(timer);
  timer = window.setTimeout(async () => {
    try {
      const eng = await loadEngine(), head = (await readHead(cap.source!)).len, from = cap.placeBefore(t0 * SPS - WARM_ROWS), first = cap.firstFrame();
      const at = from ? from.agg / AGG / SPS + cap.shift : first ? first.t : NaN, b0 = head + (from?.byte ?? 0);
      const end = b0 + Math.ceil((t1 - at + 0.1) * 6400 * SPS / 1000);
      const raw = new Uint8Array(await cap.source!.slice(b0, end).arrayBuffer()), parts: Uint8Array[] = [];
      for (let i = 0; i < raw.length; i += 65536) parts.push(raw.subarray(i, i + 65536));
      const bins = await readBins(eng, parts, { t0, t1, per, rate, avg }, t0, () => at, () => asked === key);
      if (bins && asked === key) { have = { key, bins }; rawRev.value++; }
    } catch (e) { console.error('Recording view:', e); }
  }, WAIT_MS);
}
