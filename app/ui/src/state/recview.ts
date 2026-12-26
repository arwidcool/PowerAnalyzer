// Rate and averaging of the plot of a recording, the same lists as over the live plot. Every sample unless picked otherwise.
// Only the drawing changes. Means and extremes come from the recording's rows where those are fine enough, else from its raw
// samples. A span too long to read again shows the rows, never made up points.
import { signal } from '@preact/signals';
import { Avg } from '@/engine/types';
import { loadEngine } from '@/engine/wasm';
import { readBins, type Bins } from '@/engine/live/detail';
import { AGG } from '@/engine/lab/protocol';
import { readHead, type Tab } from './capture';
import { lay, type Drawing } from './lay';
import { layRaw, rawRev } from './rawzoom';
import { rowBins } from './rowbins';
import { SPS, VIEW_RATES } from './stream';

const get = (k: string, ok: (v: number) => boolean, d: number) => { try { const v = Number(localStorage.getItem(k) ?? NaN); return ok(v) ? v : d; } catch { return d; } };
const put = (k: string, v: number) => { try { localStorage.setItem(k, String(v)); } catch { /* session only */ } };
export const recRate = signal(get('pa.recPlotRate', v => VIEW_RATES.includes(v), SPS));
export const recAvg = signal<Avg>(get('pa.recPlotAvg', v => v === 1 || v === 2, Avg.Mean) as Avg);
export function setRecView(rate: number, avg: Avg) { recRate.value = rate; recAvg.value = avg; put('pa.recPlotRate', rate); put('pa.recPlotAvg', avg); }

/** Read again at most this long a span, seconds: about 50 MB. */
const READ_MAX = 20, WAIT_MS = 60, WARM_ROWS = 20_000;
let have: { key: string; bins: Bins } | null = null, asked = '', timer = 0;

/** The drawing of the view at the picked rate, over what `w` holds already. */
export function layPicked(tab: Tab, t0: number, t1: number, n: number, w: Drawing) {
  const rate = recRate.value, avg = recAvg.value, cap = tab.cap;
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
