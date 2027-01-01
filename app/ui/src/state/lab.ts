// Data for the Math, Measure and Spectrum tabs: which samples a span is read from, and the run itself. Raw samples
// first: the live stream's raw bytes, a recording's file, or its rows when each is a sample.
// Only when none of these is left are averages used, and the tab says so.
import { loadCap, loadOnly } from './alone';
import { useEffect, useRef, useState } from 'preact/hooks';
import { rawCut } from '@/engine/live/client';
import { runLab, useLab, hasHeld, noteHeld, dropHeld } from '@/engine/lab/client';
import type { LabOut, Source, What } from '@/engine/lab/protocol';
import { nowS, liveMeans, link, SPS, RAW_KEEP, rawStart } from './stream';
import type { Capture, Tab } from './capture';
import { covered } from './pyramid';

export interface Span { t0: number; t1: number; how: 'shown' | 'ab' | 'sel' }
/** What a run is asked for once it is known where the samples come from. */
export interface Room { lo: number; hi: number; dt: number; raw: boolean }
export interface Ask {
  /** Seconds read before the span. */
  before: number;
  /** Spectrum: at least this many seconds, taken from before the span when it is shorter. */
  least?: number;
  /** Spectrum: at most this many seconds, the last ones. */
  most?: number;
  /** Averages are of no use: say so instead. */
  rawOnly?: boolean;
  make: (r: Room) => What | string;
}
export interface Result { out: LabOut; t0: number; t1: number; raw: boolean; /** Seconds per row when not raw. */ dt: number; how: Span['how'] }

const AHEAD = 0.02;
/** The live stream the times belong to. A new link starts them again, so nothing kept from the old one is used. */
let stream = -1;
function streamNow() { const id = link.value?.id; if (id !== undefined && id !== stream) { stream = id; dropHeld(); last.clear(); } return stream; }
/** Room before a held span, so a formula typed later still finds the samples its windows need. */
const HELD_BEFORE = 10.1;
const rest = () => new Promise<void>(r => setTimeout(r, 0));
const caps = new WeakMap<Capture, string>(); let capN = 0;
export const capKey = (c: Capture) => { let k = caps.get(c); if (!k) { k = `c${++capN}`; caps.set(c, k); } return k; };

/** Rows of a capture, copied in parts so no copy holds the window up. */
async function capRows(c: Capture, a: number, b: number): Promise<Source> {
  const parts: (Source & { kind: 'rows' })['parts'] = [];
  let since = performance.now();
  for (let i = a; i < b; i += 32768) {
    const j = Math.min(b, i + 32768);
    const gap = c.gaps.slice(i, j), ic = new Float64Array(j - i), pc = new Float64Array(j - i);
    for (let k = 0; k < gap.length; k++) {
      const r = i + k, n = covered(c, r);
      if (gap[k] === 1 && !c.lostN[r]) gap[k] = 3;
      if (n) { ic[k] = (c.a[r] * c.cnt[r] + c.fillA[r]) / n; pc[k] = (c.p[r] * c.cnt[r] + c.fillP[r]) / n; }
    }
    parts.push({ t: c.t.slice(i, j), i: c.a.slice(i, j), v: c.v.slice(i, j), p: c.p.slice(i, j), gap, range: c.range.slice(i, j), ic, pc });
    if (performance.now() - since > 4) { await rest(); since = performance.now(); }
  }
  return { kind: 'rows', parts };
}

interface Found { src: Source; dt: number; raw: boolean; t0: number; t1: number }
export const RAW_GONE = 'The raw samples of this part are gone.';

async function find(tab: Tab | null, s: Span, a: Ask, follow: boolean): Promise<Found | string> {
  let { t0, t1 } = s;
  if (a.most && t1 - t0 > a.most) t0 = t1 - a.most;
  if (tab) {
    const c = tab.cap, raw = c.rate >= SPS || !!c.source;
    if (!c.n) return 'No data.';
    // Rows end one block after the last row's time.
    const end = c.t1 + 1 / c.rate;
    t1 = Math.min(t1, end); t0 = Math.max(t0, c.t0);
    if (a.least && t1 - t0 < a.least) { t0 = Math.max(c.t0, t1 - a.least); t1 = Math.min(end, t0 + a.least); }
    if (!raw && a.rawOnly) return c.means ? 'This recording holds means, no raw samples.' : 'This tab holds averages. Open its .pacap file.';
    if (c.rate < SPS && c.source) return { src: { kind: 'file', blob: c.source, key: capKey(c), shift: Math.round(c.shift * SPS), near: c.placeBefore(Math.floor((t0 - a.before - AHEAD) * SPS)) }, dt: 1 / SPS, raw, t0, t1 };
    return { src: await capRows(c, c.find(t0 - a.before - 1 / c.rate), c.find(t1)), dt: 1 / c.rate, raw, t0, t1 };
  }
  const now = nowS(), oldest = rawStart();
  t1 = Math.min(t1, now);
  if (a.least && t1 - t0 < a.least) t0 = Math.max(0, t1 - a.least);
  const from = t0 - a.before - AHEAD;
  if (!follow && hasHeld(t0, t1)) return { src: { kind: 'held' }, dt: 1 / SPS, raw: true, t0, t1 };
  if (t0 >= oldest && t1 - t0 <= RAW_KEEP) {
    if (!link.peek()) return 'Not connected.';
    const f0 = Math.max(follow ? from : t0 - HELD_BEFORE, oldest), cut = await rawCut(f0, t1);
    if (cut.parts.length && isFinite(cut.at)) {
      if (!follow) noteHeld(Math.max(0, f0), t1);
      return { src: { kind: 'stream', parts: cut.parts, at: Math.round(cut.at * SPS), hold: !follow }, dt: 1 / SPS, raw: true, t0, t1 };
    }
    return 'No samples yet.';
  }
  if (a.rawOnly) return t0 >= oldest ? `Pick ${RAW_KEEP} s or less.` : RAW_GONE;
  const m = liveMeans(t0 - a.before, t1);
  return m ? { src: { kind: 'rows', parts: [m.rows] }, dt: m.dt, raw: false, t0, t1 } : 'No data.';
}

export interface Run { res: Result | null; error: string | null; busy: boolean; /** Share of a long recording read. */ part: number | null }
const NONE: Run = { res: null, error: null, busy: false, part: null };
/** The last result of each tab, so going to another dock tab and back does not count a held view again. */
const last = new Map<string, { key: string; run: Run }>();

/** Runs `ask` over the span: once for a span that stands still, again and again while the live view follows. */
export function useRun(tabKey: string, tab: Tab | null, span: () => Span | null, follow: boolean, what: string, ask: () => Ask | string): Run {
  const s0 = span(), at = s0 && !follow ? `${s0.t0.toFixed(7)}|${s0.t1.toFixed(7)}` : '';
  const key = `${tab ? '' : streamNow()}/${tab?.id ?? 0}|${tab ? capKey(tab.cap) : 0}|${follow ? 'live' : at}|${s0?.how}|${loadOnly.value ? loadCap.value : ''}|${what}`;
  const [run, set] = useState<Run>(() => { const l = last.get(tabKey); return l && l.key === key ? l.run : NONE; });
  const fns = useRef({ span, ask }); fns.current = { span, ask };
  useEffect(useLab, []);
  useEffect(() => {
    let alive = true, timer = 0, stop = () => {};
    const show = (r: Run) => { if (!alive) return; if (!r.busy) last.set(tabKey, { key, run: r }); set(r); };
    const kept = last.get(tabKey);
    if (!follow && kept?.key === key) { set(kept.run); return; }
    const go = async () => {
      const t = performance.now(), s = fns.current.span(), a = fns.current.ask();
      try {
        if (typeof a === 'string') { show({ ...NONE, error: a }); return; }
        if (!s || !(s.t1 > s.t0)) { show({ ...NONE, error: 'No data.' }); return; }
        if (!follow) show({ ...(last.get(tabKey)?.run ?? NONE), busy: true, part: null });
        const f = await find(tab, s, a, follow);
        if (!alive) return;
        if (typeof f === 'string') show({ ...NONE, error: f });
        else {
          // The left edge is a sample shown, the right edge is not: a span of 1 s holds 400 000 samples.
          const lo = Math.round(f.t0 / f.dt), hi = Math.max(lo + 1, Math.round(f.t1 / f.dt)), w = a.make({ lo, hi, dt: f.dt, raw: f.raw });
          if (typeof w === 'string') show({ ...NONE, error: w });
          else {
            const job = runLab({ ...w, lo, hi, dt: f.dt, ahead: Math.ceil(a.before / f.dt), src: f.src }, p => { if (alive) set(r => ({ ...r, busy: true, part: p })); });
            stop = job.stop;
            const out = await job.done;
            if (out) show({ ...NONE, res: { out, t0: lo * f.dt, t1: hi * f.dt, raw: f.raw, dt: f.dt, how: s.how } });
          }
        }
      } catch (e) { show({ ...NONE, error: (e as Error).message }); }
      // Live: twice a second, slower when the sums take long.
      if (alive && follow) timer = window.setTimeout(() => void go(), Math.max(500, (performance.now() - t) * 3));
    };
    void go();
    return () => { alive = false; clearTimeout(timer); stop(); };
  }, [key]);
  return run;
}

const spanText = (s: number) => (s < 1e-3 ? `${+(s * 1e6).toPrecision(4)} µs` : s < 1 ? `${+(s * 1e3).toPrecision(4)} ms` : s < 120 ? `${+s.toPrecision(4)} s` : `${+(s / 60).toPrecision(4)} min`);
export { spanText };
/** What must be said about a result: the span when it is not the part shown, averages, lost samples. */
export function notes(r: Result | null, gone?: string): { text: string; warn: boolean }[] {
  if (!r) return [];
  const o: { text: string; warn: boolean }[] = [];
  if (r.how !== 'shown') o.push({ text: `${r.how === 'ab' ? 'A to B' : 'Selection'}, ${spanText(r.t1 - r.t0)}`, warn: false });
  if (!r.raw) o.push({ text: gone ?? `From averages of ${spanText(r.dt)}. No raw samples.`, warn: true });
  if (r.out.cover.lost > 0) o.push({ text: r.raw ? `${r.out.cover.lost.toLocaleString('en')} samples lost` : 'Samples lost', warn: true });
  if (r.out.cover.none > 0) o.push({ text: r.raw ? `${r.out.cover.none.toLocaleString('en')} samples not measured` : 'Part not measured', warn: false });
  return o;
}
