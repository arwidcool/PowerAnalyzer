// Which samples the logic lines are read from, and the run in the lab worker. Live: only what is new since the last
// run is sent, so the lines can follow the plot. Runs only while the Logic tab is open.
import { signal } from '@preact/signals';
import { useEffect, useRef } from 'preact/hooks';
import { rawCut } from '@/engine/live/client';
import { runLab, useLab } from '@/engine/lab/client';
import type { LogicAsk, LogicOut, Source } from '@/engine/lab/protocol';
import { nowS, link, SPS, RAW_KEEP, rawStart } from './stream';
import { RAW_GONE } from './lab';
import type { Capture, Tab } from './capture';
import { dec, port } from './logic';
import { pinLabel, pinNames } from './pins';
import { decCode, decFault } from './logicmath';
import { holdCols, type Cols } from './logicview';

/** Decoded items in the list, and boxes drawn at most. */
export const LIST_MAX = 20_000, BOX_MAX = 1500;
export interface LogicRes { out: LogicOut; tab: number }
/** The newest result. The plot reads it with every frame, the text twice a second. */
export const newest: { res: LogicRes | null; n: number } = { res: null, n: 0 };
export interface Shown { res: LogicRes | null; list: NonNullable<LogicOut['list']> | null; error: string | null; note: string | null; part: number | null; busy: boolean }
const NONE: Shown = { res: null, list: null, error: null, note: null, part: null, busy: false };
export const shown = signal<Shown>(NONE);

const caps = new WeakMap<Capture, string>(); let capN = 0;
export const capOf = (c: Capture) => { let k = caps.get(c); if (!k) { k = `logic${++capN}`; caps.set(c, k); } return k; };
/** Why a recording has no lines, or its file. */
export function capSource(c: Capture): string | Source { return c.source ? { kind: 'file', blob: c.source, key: capOf(c), shift: Math.round(c.shift * SPS) } : c.means ? 'This recording holds means, no raw samples.' : 'This tab holds no raw samples.'; }

/** What the worker holds of the live stream, samples. */
let live: { id: number; from: number; end: number } | null = null;
const NO_NEW: Source = { kind: 'stream', parts: [], at: 0, hold: false };
const LEAD = 0.15, OVER = 0.03;
/** Recordings up to this length are decoded whole, so the list holds everything. */
const WHOLE = 60;

/** Runs the decoder over what is shown. `width`: columns wanted. */
export function useLogic(tab: Tab | null, span: () => [number, number] | null, follow: boolean, width: () => number) {
  const fns = useRef({ span, width }); fns.current = { span, width };
  const s0 = follow ? null : span(), d = dec.value, code = decCode(d).join(), fault = decFault(d), id = link.value?.id ?? -1, w = Math.round(width() / 100);
  const listening = tab ? true : port.value?.listen !== 'OFF' && !!port.value;
  const key = `${tab ? `t${tab.id}/${tab.cap.n}` : `l${id}`}|${follow ? 'live' : s0?.map(x => x.toFixed(7)).join('|')}|${code}|${fault}|${follow ? '' : w}|${listening}`;
  useEffect(() => { live = null; newest.res = null; shown.value = NONE; const end = useLab(); return () => { end(); live = null; }; }, []);
  useEffect(() => {
    let alive = true, timer = 0, stop = () => {}, listAt = 0;
    const tid = tab?.id ?? 0;
    if (newest.res && newest.res.tab !== tid) { newest.res = null; newest.n++; }
    const say = (p: Partial<Shown>) => { if (alive) shown.value = { ...(shown.peek().res?.tab === tid ? shown.peek() : NONE), ...p }; };
    const once = async (): Promise<boolean> => {
      const v = fns.current.span(), t = performance.now();
      if (!v || !(v[1] > v[0])) { say({ ...NONE, error: tab ? 'No data.' : 'No samples yet.' }); return true; }
      let [t0, t1] = v, src: Source, of: string, fresh = false, keep: number | undefined, note: string | null = null, lo: number, hi: number;
      if (tab) {
        const c = tab.cap, s = capSource(c); if (typeof s === 'string') { say({ ...NONE, error: s }); return true; }
        const end = c.t1 + 1 / c.rate, all = end - c.t0 <= WHOLE;
        src = s; of = capOf(c); lo = Math.round((all ? c.t0 : t0) * SPS); hi = Math.round((all ? end : Math.min(end, t1)) * SPS);
      } else {
        if (!link.peek()) { say({ ...NONE, error: 'No instrument.' }); return true; }
        const now = nowS(), held = rawStart(), oldest = follow ? Math.max(0, now - RAW_KEEP + 0.4) : Math.max(held, Math.min(now, t1) - RAW_KEEP), need = Math.max(t0 - LEAD, follow || !live || live.id !== id ? oldest : Math.min(oldest, live.from / SPS));
        // Not listening and nothing left of it in view.
        if (follow && !listening && newest.res && newest.res.out.mask === 0) { if (shown.peek().error === 'No instrument.') say({ error: null }); return true; }
        of = `live${id}`;
        fresh = !live || live.id !== id || live.from / SPS > need + 0.6 || (live.end / SPS < oldest && t1 > live.end / SPS)
          // A still view far past the last decoded sample starts anew before it: the samples between fill the engine's time.
          || (!follow && t0 - LEAD > live.end / SPS + 1);
        const from = fresh ? Math.max(t0 - LEAD, oldest) : live!.end / SPS - OVER, upto = follow ? now : Math.min(now, t1 + LEAD);
        if (fresh || upto > live!.end / SPS) {
          const cut = await rawCut(Math.max(0, from), upto);
          if (!alive) return false;
          if (!cut.parts.length || !isFinite(cut.at)) { say({ ...NONE, error: t1 < held ? RAW_GONE : 'No samples yet.' }); return !follow; }
          src = { kind: 'stream', parts: cut.parts, at: Math.round(cut.at * SPS), hold: false };
        } else src = { kind: 'stream', parts: [], at: 0, hold: false };
        if (follow) keep = Math.round((RAW_KEEP - 0.5) * SPS);
        lo = Math.round(t0 * SPS); hi = Math.round(t1 * SPS);
      }
      const n = Math.max(50, Math.min(4000, fns.current.width())), per = (t1 - t0) * SPS / n, a = Math.floor(t0 * SPS / per) * per;
      const list = !follow || t - listAt >= 500 ? LIST_MAX : undefined;
      const ask: LogicAsk = { what: 'logic', of, fresh, dec: fault ? Float64Array.of(0) : decCode(dec.peek()), keep, list, view: { from: a, per, n: follow ? Math.min(6000, Math.ceil((nowS() * SPS - a) / per) + 1) : n + 1, items: BOX_MAX } };
      if (!follow) say({ busy: true, part: null });
      const job = runLab({ ...ask, lo, hi, ahead: Math.round(LEAD * SPS), dt: 1 / SPS, src }, f => say({ part: f }));
      stop = job.stop;
      const o = (await job.done)?.logic;
      if (!o) { if (!tab) live = null; return false; }
      if (!tab) { live = { id, from: o.first, end: o.last }; if (o.first / SPS > t0 + 0.01 && t0 > 0) note = !follow && t1 - t0 > RAW_KEEP ? `Decoded: the last ${RAW_KEEP} s.` : RAW_GONE; }
      if (o.full) note = `Too many edges. Held from ${(o.first / SPS).toFixed(3)} s.`;
      if (!alive) return false;
      if (o.view) holdCols(o.view);
      newest.res = { out: o, tab: tid }; newest.n++;
      if (o.list) { listAt = t; say({ res: newest.res, list: o.list, error: null, note, part: null, busy: false }); }
      return true;
    };
    const go = async () => {
      const t = performance.now(); let ok = false;
      try { ok = await once(); } catch (e) { live = null; say({ ...NONE, error: (e as Error).message }); }
      if (!alive) return;
      const v = fns.current.span(), took = performance.now() - t;
      // Live: as often as the plot moves by a few pixels.
      if (follow) timer = window.setTimeout(() => void go(), Math.max(ok && v ? Math.min(250, Math.max(50, (v[1] - v[0]) * 5)) : 250, took * 2));
    };
    // A view that is being dragged: only where it stops for a moment.
    timer = window.setTimeout(() => void go(), follow ? 0 : 150);
    return () => { alive = false; clearTimeout(timer); stop(); };
  }, [key]);
}

/** Single samples of what is held, as columns. */
export async function fineCols(tab: Tab | null, from: number, n: number): Promise<Cols | null> {
  const src: Source | string = tab ? capSource(tab.cap) : NO_NEW, res = newest.res;
  if (typeof src === 'string' || !res || res.tab !== (tab?.id ?? 0)) return null;
  const { first, last } = res.out;
  const r = await runLab({ what: 'logic', of: tab ? capOf(tab.cap) : `live${link.peek()?.id}`, dec: decFault(dec.peek()) ? Float64Array.of(0) : decCode(dec.peek()), view: { from, per: 1, n, items: 0 }, lo: first, hi: last, ahead: 0, dt: 1 / SPS, src }).done;
  return r?.logic?.view ?? null;
}

/** Every decoded item held of what is shown, for a file. */
export async function allItems(tab: Tab | null): Promise<Float64Array> {
  const src: Source | string = tab ? capSource(tab.cap) : { kind: 'stream', parts: [], at: 0, hold: false };
  if (typeof src === 'string') throw new Error(src);
  const res = newest.res; if (!res) return new Float64Array(0);
  const { first, last } = res.out;
  const r = await runLab({ what: 'logic', of: tab ? capOf(tab.cap) : `live${link.peek()?.id}`, dec: decCode(dec.peek()), list: 1e9, lo: first, hi: last, ahead: 0, dt: 1 / SPS, src }).done;
  return r?.logic?.list?.items ?? new Float64Array(0);
}

/** Share of the time each line of a recording was high, `n` steps of `per` samples from sample `from`. */
export async function lineShares(c: Capture, from: number, per: number, n: number): Promise<{ shares: Float32Array; mask: number }> {
  const src = capSource(c); if (typeof src === 'string') throw new Error(src);
  const r = await runLab({ what: 'logic', of: `${capOf(c)}x`, dec: Float64Array.of(0), shares: { from, per, n }, lo: Math.floor(from), hi: Math.ceil(from + per * n), keep: 1000, ahead: 0, dt: 1 / SPS, src }).done;
  if (!r?.logic?.shares) throw new Error('The logic lines were not read.');
  if (r.logic.full) throw new Error('Too many edges for one block. Choose shorter blocks.');
  return { shares: r.logic.shares, mask: r.logic.mask };
}

/* ---------- CSV ---------- */
/** Column names. Averaged rows hold the share of the block each line was high. */
export const lineHeads = (avg: boolean) => pinNames.peek().map((_, i) => `${pinLabel(i, pinNames.peek()).replace(/[",\n]/g, ' ')}${avg ? ' high share' : ''}`);
/** The cells D0 to D7 of each row, read a piece at a time. Empty where a line was not sampled. `per`: block length in
 *  seconds, 0 for every sample. */
export function lineCells(c: Capture, t0: number, t1: number, per: number) {
  const step = per ? per * SPS : 1, from = per ? t0 * SPS : Math.round(t0 * SPS), all = Math.max(1, Math.ceil((t1 * SPS - from) / step) + 1);
  const size = Math.max(1, Math.min(1 << 16, Math.floor(20 * SPS / step)));
  let a = 0, n = 0, sh: Float32Array = new Float32Array(0), mask = 0;
  const at = (k: number): string | null => {
    if (k < a || k >= a + n) return null;
    let s = '';
    for (let i = 0; i < 8; i++) { const v = sh[(k - a) * 8 + i]; s += (i ? ',' : '') + (v >= 0 ? (per ? +v.toFixed(4) : v) : ''); }
    return s;
  };
  return {
    of: (t: number) => Math.round(t * SPS) - from,
    at, mask: () => mask,
    async read(k: number): Promise<string> {
      a = Math.max(0, k); n = Math.max(1, Math.min(size, all - a));
      const r = await lineShares(c, from + a * step, step, n); sh = r.shares; mask |= r.mask;
      return at(k) ?? '';
    },
  };
}
