// Rate and averaging of the plot of a recording: the picks of the live plot, one setting for both (owner 12-27: 1:1).
// Only the drawing changes. A rate under 400 kSPS with Mean or Off draws the samples of that rate and nothing else: no
// peak higher than its highest sample, the same at every zoom (owner 12-29). Where the rows hold whole samples of the
// rate they make them, else the raw bytes are read through the engine once. Zoomed in past the rows, the span is read
// again. Until a read is done the trace is empty, never a stand-in of another rate.
import { loadEngine } from '@/engine/wasm';
import { breather } from '@/engine/hist';
import { alone } from '@/engine/alone';
import { Avg, ROW } from '@/engine/types';
import { readBins, type Bins } from '@/engine/live/detail';
import { AGG } from '@/engine/lab/protocol';
import { readHead, type Capture, type Tab } from './capture';
import { capKey } from './lab';
import { lay, type Drawing } from './lay';
import { layRaw, rawRev } from './rawzoom';
import { rowBins } from './rowbins';
import { rateRows, addPoint, fromRows } from './raterows';
import { Pyramid, type ColsOut, type Rows } from './pyramid';
import { ofRate } from './drawn';
import { SPS, liveAvg, liveRate } from './stream';

/** Read again at most this long a span, seconds: about 60 MB. */
const READ_MAX = 20, WAIT_MS = 60, WARM_ROWS = 20_000, KEPT = 3;
let have: { key: string; bins: Bins } | null = null, asked = '', timer = 0;

/** The samples of one pick as rows of the recording's length, with the pyramid that reads them. Null while they are made. */
interface Series { rows: Rows; pyr: Pyramid }
const series = new WeakMap<Capture, Map<string, Series | null>>();
let making = 0;
/** Samples are being read: the plot draws again when they are there. */
export const reading = () => making > 0;

function seriesOf(cap: Capture, rate: number, avg: number): Series | null {
  let all = series.get(cap); if (!all) series.set(cap, all = new Map());
  const key = `${rate}|${avg}|${cap.n}`, got = all.get(key);
  if (got !== undefined) return got;
  // The newest few picks are kept: a long recording's rows are many.
  for (const [k, v] of all) if (all.size >= KEPT && v) all.delete(k);
  const per = SPS / rate, row = Math.round(SPS / cap.rate), done = (rows: Rows) => { const s = { rows, pyr: new Pyramid(SPS) }; all!.set(key, s); return s; };
  // Rows that are whole parts of a sample of the rate make it exactly. Without raw bytes the rows are all there is.
  if (!cap.source || (avg === Avg.Mean && per % row === 0)) return done(fromRows(cap, per));
  all.set(key, null); making++;
  void read(cap, rate, avg).then(done, e => { console.error('Recording view:', e); all!.delete(key); }).finally(() => { making--; rawRev.value++; });
  return null;
}
/** Every sample of the file through the engine at the pick, each put in the row it starts in. */
async function read(cap: Capture, rate: number, avg: number): Promise<Rows> {
  const eng = await loadEngine(), head = (await readHead(cap.source!)).len, rest = breather();
  // Its time 0 is the first frame, as the capture's: the blocks are the same ones.
  const p = alone(new eng.Processor(rate, avg, 10, Avg.Off)), b = new Float64Array(ROW * 4096), out = rateRows(cap);
  let i = 0;
  const take = () => { for (let k; (k = p.takeLive(b)) > 0;) for (let j = 0; j < k; j++) { const o = j * ROW, t = b[o] / SPS + cap.shift; while (i + 1 < cap.n && cap.t[i + 1] <= t + 1e-9) i++; addPoint(out, i, b, o); } };
  try {
    for (let at = head; at < cap.source!.size; at += 1 << 20) {
      const c = new Uint8Array(await cap.source!.slice(at, at + (1 << 20)).arrayBuffer());
      for (let k = 0; k < c.length; k += 32768) { p.feed(c.subarray(k, k + 32768)); take(); await rest(); }
    }
    p.finish(); take();
  } finally { p.free?.(); }
  return out;
}

/** The columns of a recording for what reads beside the plot: the strip, the windows of peaks, the references. Of the
 *  picked rate, as the plot; no span of their own is read, so the plot's read is not pushed aside. */
export function pickedCols(tab: Tab, t0: number, t1: number, n: number): ColsOut {
  const w = tab.cap.cols(t0, t1, n), rate = liveRate.value, avg = liveAvg.value;
  if (ofRate(rate, avg)) laySeries(tab, t0, t1, n, w, rate, avg, false);
  return w;
}
/** The drawing of the view at the pick, over what `w` holds already. True: the traces show means. */
export function layPicked(tab: Tab, t0: number, t1: number, n: number, w: Drawing): boolean {
  const rate = liveRate.value, avg = liveAvg.value;
  if (rate >= SPS) layRaw(tab, t0, t1, n, w);
  else if (!ofRate(rate, avg)) layExtremes(tab, t0, t1, n, w, rate, avg);
  else laySeries(tab, t0, t1, n, w, rate, avg, true);
  return ofRate(rate, avg) && avg === Avg.Mean;
}
function laySeries(tab: Tab, t0: number, t1: number, n: number, w: Drawing, rate: number, avg: number, mayRead: boolean) {
  const cap = tab.cap, per = SPS / rate, row = SPS / cap.rate, col = (t1 - t0) * SPS / n;
  // Zoomed in past the rows, and the rows hold several samples of the rate: the span itself is read.
  if (mayRead && cap.source && row > per && col < row && t1 - t0 <= READ_MAX) { if (laySpan(tab, t0, t1, n, w, rate, avg)) return; }
  const s = seriesOf(cap, rate, avg);
  const q = s?.pyr.cols(s.rows, t0, t1, n);
  for (const k of ['amps', 'volts', 'watts'] as const) {
    if (q) { w[k].mn.set(q[k].mn); w[k].mx.set(q[k].mx); } else { w[k].mn.fill(NaN); w[k].mx.fill(NaN); }
  }
}
/** Min/max: the raw extremes of each block of the rate. */
function layExtremes(tab: Tab, t0: number, t1: number, n: number, w: Drawing, rate: number, avg: number) {
  const cap = tab.cap, per = SPS / rate, a = t0 * SPS, col = (t1 - t0) * SPS / n;
  if (per >= SPS / cap.rate - 1e-6 || !cap.source || t1 - t0 > READ_MAX) { lay(rowBins(cap, t0, t1, Math.max(per, SPS / cap.rate), true), a, col, n, w); return; }
  if (!laySpan(tab, t0, t1, n, w, rate, avg)) lay(rowBins(cap, t0, t1, SPS / cap.rate, true), a, col, n, w); // the same extremes until read
}
/** The span's own samples at the pick, read from the raw bytes. False while they are read: nothing is laid. */
function laySpan(tab: Tab, t0: number, t1: number, n: number, w: Drawing, rate: number, avg: number): boolean {
  const cap = tab.cap, per = SPS / rate, a = t0 * SPS, col = (t1 - t0) * SPS / n;
  const key = `${tab.id}|${capKey(cap)}|${t0}|${t1}|${rate}|${avg}`;
  if (have?.key === key) { lay(have.bins, a, col, n, w); return true; }
  if (asked === key) return false;
  asked = key; clearTimeout(timer);
  timer = window.setTimeout(async () => {
    making++;
    try {
      const eng = await loadEngine(), head = (await readHead(cap.source!)).len, from = cap.placeBefore(t0 * SPS - Math.max(WARM_ROWS, 2 * per)), first = cap.firstFrame();
      const at = from ? from.agg / AGG / SPS + cap.shift : first ? first.t : NaN, b0 = head + (from?.byte ?? 0);
      const end = Math.min(cap.source!.size, head + cap.bytesTo(t1 * SPS));
      const raw = new Uint8Array(await cap.source!.slice(b0, end).arrayBuffer()), parts: Uint8Array[] = [];
      for (let i = 0; i < raw.length; i += 65536) parts.push(raw.subarray(i, i + 65536));
      const bins = await readBins(eng, parts, { t0, t1, per, rate, avg, grid: Math.round(cap.shift * SPS) }, t0, () => at, () => asked === key);
      if (bins && asked === key) { have = { key, bins }; rawRev.value++; }
    } catch (e) { console.error('Recording view:', e); }
    finally { making--; }
  }, WAIT_MS);
  return false;
}
