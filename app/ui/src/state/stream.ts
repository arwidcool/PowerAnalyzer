// The live data path, the same in every build: raw PAS1 bytes -> live core (worker, pa-wasm) -> live rows ring -> plot.
// Data is used when it lands (owner 12-16): bytes go into the engine the moment the link hands them over, rows into
// the ring the moment the core has them; the screen draws once per frame. Raw samples first: the engine sees every sample; the ring only holds
// the reduced live view.
import { ZOOM_MIN } from './plotmath';
import { Since, type SinceFig, type SinceQ } from './since';
import { totalsFrom, resetTotal, counted, statsFromStart, resetStat, type TotalQ, type StatQ } from './tally.ts';
import { silence } from '@/link/silence';
import { nextFrame } from './popout';
import { signal, computed, effect } from '@preact/signals';
import { Avg, ROW } from '@/engine/types';
import { send as core, sinks, coreBins, coreSpan } from '@/engine/live/client';
import { ZoomStore, type Ask } from './zoomstore';
import { RAW_HOLD } from '@/engine/live/protocol';
import { TAKEN } from '@/link/device';
import { drawn, ofRate, type Drawn } from './drawn';
import type { Batch } from '@/engine/live/protocol';
import { openLink, type Link } from '@/link';
import { desktopRecChunk } from '@/link/desktop';
import { recordBytes, rawTap, rec, stopRecording } from './record';
import { showToast } from './ui';
import { trigAgain, trigRow, trigSrc, trigEdges, trigTimed, trigTick } from './trigger';
import type { Cols } from '@/shell/plot';
import { liveClock } from './clock';

import { READ_MAX, READ_DEF, clampRead, meanOfLast, voltsOfLast } from './readavg';
import { KSum } from './pyramid';
import { lay } from './lay';
import { LATE_S, paceFor } from './pace.ts';
import { addOwn, liveOwn } from './ownspan.ts';
import { addRelays, liveRelays } from './relays.ts';
import { HOLE, markHole, isQuiet, kindOf, mark, rowKind, settle, worse } from './gapkind.ts';
import { ViewPts } from './viewpts';
import { Roll } from './roll.ts';
import { LossLog } from './losswatch';
export { KSum };

/** Per-channel sample rate of the unit: row times are in these samples. */
export const SPS = 400_000;
export const RING = 1 << 18; // live rows kept: 26 s at 10 kSPS

/** Longer history for long windows: min/max/mean of the live rows per bin, every row counted. 1000 rows/s keeps
 *  4 min, 100 rows/s 87 min, 10 rows/s 3.6 h, 1 row/s 36 h. A bin that had a gap stays marked as a gap. */
const NONE = 9;
class Level {
  t: Float64Array; a: Float64Array; amin: Float32Array; amax: Float32Array; v: Float64Array; vmin: Float32Array; vmax: Float32Array;
  /** Exact mean of v*i of the bin and its extremes. */
  p: Float64Array; pmin: Float64Array; pmax: Float64Array;
  /** `cnt`: valid samples behind the bin (the weight of its means); `cov`: samples of time its valid data covers. */
  cnt: Float64Array; cov: Float64Array; gapN: Float64Array;
  /** Samples without a value by kind, each once. */
  lostN: Float64Array; skipN: Uint32Array; unmeasN: Uint32Array; private none = [0, 0, 0];
  /** What the short pauses count for charge and energy. */
  fillA: Float64Array; fillP: Float64Array; private fa = new KSum(); private fp = new KSum();
  /** Mean voltage of every sample that has one, with or without a current. */
  vm: Float64Array; private vo = 0; private von = 0;
  /** Kind of what is missing (state/gapkind.ts). */
  gaps: Uint8Array; ok: Uint8Array; range: Int8Array; /** Finest range, NONE without a current. */ fine: Int8Array; head = 0; count = 0;
  private bin = -1; private n = 0; private st = 0; private g = 0; private q = 0; private rg = -1; private fl = NONE;
  private sa = new KSum(); private sv = new KSum(); private sp = new KSum(); private wn = 0; private cv = 0; private gn = 0;
  private lo = [Infinity, Infinity, Infinity]; private hi = [-Infinity, -Infinity, -Infinity];
  constructor(readonly size: number, readonly per: number /* samples per bin */) {
    this.t = new Float64Array(size); this.a = new Float64Array(size); this.amin = new Float32Array(size); this.amax = new Float32Array(size);
    this.p = new Float64Array(size); this.pmin = new Float64Array(size); this.pmax = new Float64Array(size);
    this.cnt = new Float64Array(size); this.cov = new Float64Array(size); this.gapN = new Float64Array(size); this.vm = new Float64Array(size);
    this.lostN = new Float64Array(size); this.skipN = new Uint32Array(size); this.unmeasN = new Uint32Array(size); this.fillA = new Float64Array(size); this.fillP = new Float64Array(size);
    this.v = new Float64Array(size); this.vmin = new Float32Array(size); this.vmax = new Float32Array(size);
    this.gaps = new Uint8Array(size); this.ok = new Uint8Array(size); this.range = new Int8Array(size); this.fine = new Int8Array(size);
  }
  /** One live row: `gaps` gap points in it, `n` valid samples behind its means (the weight), then its samples
   *  without a value: lost, skipped, not measured. Those in no gap are short pauses, `fa` and `fp`
   *  their charge and energy. A row with gaps still adds its valid samples; the bin is marked as holding a gap. */
  add(t: number, a: number, amn: number, amx: number, v: number, vmn: number, vmx: number, gaps: number, kind: number, range: number,
      p: number, pmn: number, pmx: number, n: number, lost: number, skip: number, unmeas: number, fa: number, fp: number) {
    const b = Math.floor(t / this.per);
    if (b !== this.bin) { this.flush(); this.bin = b; }
    if (gaps) { this.g = worse(this.g, kind); this.gn += Math.abs(gaps); } else if (kind) this.q = worse(this.q, kind);
    this.none[0] += lost; this.none[1] += skip; this.none[2] += unmeas; this.fa.add(fa); this.fp.add(fp); this.cv += n + lost + skip + unmeas - Math.abs(gaps);
    if (onlyV(gaps, n, v, vmn, vmx)) {
      const k = Math.abs(gaps); this.vo += v * k; this.von += k; if (range > this.rg) this.rg = range;
      if (vmn < this.lo[1]) this.lo[1] = vmn; if (vmx > this.hi[1]) this.hi[1] = vmx;
    }
    if (!(n > 0)) return;
    this.n++; this.st += t; this.wn += n;
    this.sa.add(a * n); this.sv.add(v * n); this.sp.add(p * n);
    if (amn < this.lo[0]) this.lo[0] = amn; if (amx > this.hi[0]) this.hi[0] = amx;
    if (vmn < this.lo[1]) this.lo[1] = vmn; if (vmx > this.hi[1]) this.hi[1] = vmx;
    if (pmn < this.lo[2]) this.lo[2] = pmn; if (pmx > this.hi[2]) this.hi[2] = pmx;
    if (range > this.rg) this.rg = range; if (range >= 0 && range < this.fl) this.fl = range;
  }
  private clear() {
    this.n = 0; this.st = 0; this.g = 0; this.q = 0; this.rg = -1; this.fl = NONE; this.wn = 0; this.cv = 0; this.gn = 0; this.vo = 0; this.von = 0; this.none.fill(0);
    for (const k of [this.sa, this.sv, this.sp, this.fa, this.fp]) { k.s = 0; k.c = 0; }
    this.lo.fill(Infinity); this.hi.fill(-Infinity);
  }
  private flush() {
    if (this.bin < 0 || (!this.n && !this.g && !this.q)) return;
    const h = this.head;
    this.t[h] = this.n ? this.st / this.n : (this.bin + 0.5) * this.per;
    const w = this.wn;
    this.a[h] = w ? this.sa.get() / w : 0; this.v[h] = w ? this.sv.get() / w : 0; this.p[h] = w ? this.sp.get() / w : 0;
    this.amin[h] = this.lo[0]; this.amax[h] = this.hi[0]; this.vmin[h] = this.lo[1]; this.vmax[h] = this.hi[1];
    this.pmin[h] = this.lo[2]; this.pmax[h] = this.hi[2];
    this.vm[h] = w + this.von ? (this.sv.get() + this.vo) / (w + this.von) : NaN;
    this.cnt[h] = w; this.cov[h] = this.cv; this.gapN[h] = this.gn;
    [this.lostN[h], this.skipN[h], this.unmeasN[h]] = this.none;
    this.fillA[h] = this.fa.get(); this.fillP[h] = this.fp.get();
    this.gaps[h] = this.g || (this.n ? 0 : this.q); this.ok[h] = this.n ? 1 : 0; this.range[h] = this.rg; this.fine[h] = this.fl;
    this.head = (h + 1) % this.size; if (this.count < this.size) this.count++;
    this.clear();
  }
  reset() { this.head = 0; this.count = 0; this.bin = -1; this.clear(); }
  /** Start of the bin still being filled, in samples: rows from here on are not in the level yet. */
  open() { return this.bin < 0 ? 0 : this.bin * this.per; }
  /** Oldest time held, in samples. */
  oldest() { return this.count ? this.t[(this.head + this.size - this.count) % this.size] : Infinity; }
}
/** A row without a current that still measured the voltage. `gaps` below 0: nothing else is missing. Without any
 *  voltage the engine writes zeros. */
const onlyV = (gaps: number, n: number, v: number, lo: number, hi: number) => !(n > 0) && (gaps < 0 || (gaps > 0 && (v !== 0 || lo !== 0 || hi !== 0)));
const levels = [new Level(1 << 18, SPS / 1000), new Level(1 << 19, SPS / 100), new Level(1 << 17, SPS / 10), new Level(1 << 17, SPS)];
/** Shortest and longest live window, seconds. */
export const WIN_MIN = ZOOM_MIN, WIN_MAX = 36 * 3600;

const ring = {
  t: new Float64Array(RING), a: new Float64Array(RING), amin: new Float64Array(RING), amax: new Float64Array(RING),
  v: new Float64Array(RING), vmin: new Float64Array(RING), vmax: new Float64Array(RING),
  p: new Float64Array(RING), pmin: new Float64Array(RING), pmax: new Float64Array(RING), n: new Float64Array(RING),
  /** Points without a value. Negative: only the current has none. */
  gaps: new Float64Array(RING), /** Why, see state/gapkind.ts. */ kind: new Uint8Array(RING), range: new Int8Array(RING), head: 0, count: 0,
  /** Of each row, samples without a value by kind, short pauses too. `cov`: samples of time it covers. */
  lostN: new Float64Array(RING), skipN: new Uint16Array(RING), unmeasN: new Uint16Array(RING), cov: new Uint16Array(RING),
  /** What the short pauses count for charge and energy. */ fillA: new Float64Array(RING), fillP: new Float64Array(RING),
};

export interface Readout { volts: number; amps: number; watts: number; range: number;
  /** Charge and energy since their own reset (state/tally.ts), and the charge of the mean current since its own. */
  coulombs: number; joules: number; meanQ: number; gapPoints: number; ampsMean: number;
  /** Mean power over every raw sample since the totals started: the mean of v*i, never mean V times mean I. */
  wattsMean: number;
  /** Largest power of any raw sample since its reset, `maxAt`. */
  wattsMax: number; maxAt: number; /** Finest range of the figures, and the range of the largest power. */ fine: number; maxRange: number }
/** `away`: seconds the unit was gone or restarting, in no other count. `valid`: samples of the current, 400,000 a second. */
export interface Counters { frames: number; lost: number; away: number; drop: number; blank: number; resync: number; seqGap: number; bad: number; valid: number }

export const link = signal<Link | null>(null);
export const linkError = signal<string | null>(null);
export const readout = signal<Readout>({ volts: NaN, amps: NaN, watts: NaN, range: -1, coulombs: 0, joules: 0, meanQ: 0, gapPoints: 0, ampsMean: NaN, wattsMean: NaN, wattsMax: NaN, maxAt: 0, fine: -1, maxRange: -1 });
export const counters = signal<Counters>({ frames: 0, lost: 0, away: 0, drop: 0, blank: 0, resync: 0, seqGap: 0, bad: 0, valid: 0 });
export const uncorrected = signal(true);
/** Rows per second of the live history. Totals, statistics, pulses and the trigger always use these. */
export const BASE_RATE = 10_000;
const kept = (k: string, ok: (v: number) => boolean, d: number) => { try { const v = Number(globalThis.localStorage?.getItem(k) ?? NaN); return ok(v) ? v : d; } catch { return d; } };
const keep = (k: string, v: number) => { try { globalThis.localStorage?.setItem(k, String(v)); } catch { /* session only */ } };
/** What the live plot draws: points per second and how each point is made. Only the drawing changes with these. */
export const VIEW_RATES = [400_000, 100_000, 10_000, 1000, 100, 10];
export const VIEW_AVGS: [Avg, string][] = [[Avg.Off, 'Off'], [Avg.Mean, 'Mean'], [Avg.MinMax, 'Min/max']];
export const liveRate = signal(kept('pa.liveRate', v => VIEW_RATES.includes(v), BASE_RATE));
/** Mean unless picked otherwise (owner 12-22: a rate shows the averaged trace). */
export const liveAvg = signal<Avg>(kept('pa.plotAvg', v => v === 0 || v === 1 || v === 2, Avg.Mean) as Avg);
export function setView(rate: number, avg: Avg) {
  liveRate.value = rate; liveAvg.value = avg; keep('pa.liveRate', rate); keep('pa.plotAvg', avg);
  now = { rate, avg, raw: rate >= SPS, keep: 0 }; openView();
}
/** What the plot draws now: the picked points, or the samples of a zoom (state/drawn.ts). */
let now: Drawn = { rate: liveRate.peek(), avg: liveAvg.peek(), raw: false, keep: 0 };
/** The plot runs this far behind the newest point at most, seconds. */
const LATE = 0.25;
/** A picked rate always shows means. Off or Min/max can be picked after it. */
export const pickRate = (rate: number) => setView(rate, Avg.Mean);
/** The big figures: one reading every this many seconds, the mean over that time (state/readavg.ts has the steps). */
export const readAvg = signal(clampRead(kept('pa.readAvg', v => v > 0 && v <= READ_MAX, READ_DEF)));
export function setReadAvg(s: number) { readAvg.value = clampRead(s); keep('pa.readAvg', readAvg.value); }
export const frameTick = signal(0);
/** Stream bytes per second and screen frames per second, over the last second. */
export const rates = signal({ bytes: 0, fps: 0 });
/** Where the totals count from, each its own (times in ms since epoch). */
export const totalsAt = signal(totalsFrom(Date.now()));
/** Where each card of Statistics counts from. */
export const statsFrom = signal(statsFromStart());

let stopStream: (() => void) | null = null;

/** The points the plot draws when they are not the history's own min and max. Means at 10 kSPS and below are the means
 *  the history already holds, so a new rate shows at once over the whole plot. Other points come from a second engine
 *  in the core, from a few seconds back on. */
/** The means of the live rows (-1) and of the levels 0 to 2, kept all the time: a picked rate shows its own means as
 *  far back as the history goes, never coarser ones. */
const means = [-1, 0, 1, 2].map(k => (k < 0 ? new ViewPts(RING, SPS / BASE_RATE) : new ViewPts(levels[k].size, levels[k].per)));
/** Points of the core. What was drawn before stays on screen until the new ones have caught up with the stream: they are made from
 *  old to new, so the right end was empty for seconds and the auto scale ran to 3 A (owner 12-29). */
let pts = new ViewPts(), before = new ViewPts(), waits = false, ptsRate = 0; /** Views of the core they belong to. */ let ptsOf = 0, beforeOf = 0;
/** Seconds back the core's points are made from the raw samples held, and the length of the view. */
let back = 0, shownSpan = 0;
/** Off and 100 kSPS are not in the history: their points come from the raw samples, as far back as the view is long. */
const backFor = (span: number) => Math.max(8, 2 ** Math.ceil(Math.log2(span + 1)));
/** `src`: -1 the live rows, 0 and up a level of the history, null the core. */
let view: { id: number; src: number | null } | null = null, views = 0;
/** One mean of the history as a point. A block that lost samples is the mean of the valid ones, its gap mark stays. */
function meanPt(to: ViewPts, q: Level | typeof ring, i: number, n: number) {
  const v = q instanceof Level ? q.vm[i] : n > 0 || onlyV(q.gaps[i], n, q.v[i], q.vmin[i], q.vmax[i]) ? q.v[i] : NaN;
  const a = n > 0 ? q.a[i] : NaN, p = n > 0 ? q.p[i] : NaN; // a block without a current keeps its voltage
  if (v === v) to.add(q.t[i], a, a, v, v, p, p);
}
function openView() {
  const r = now.rate, avg = now.avg as Avg, base = r === BASE_RATE && avg === Avg.MinMax, id = ++views;
  const src = avg !== Avg.Mean || r > BASE_RATE ? null : r === BASE_RATE ? -1 : levels.findIndex(L => L.per === SPS / r);
  view = base ? null : { id, src };
  if (view && src === null) { if (!waits) { [pts, before] = [before, pts]; beforeRate = ptsRate; beforeOf = ptsOf; } pts.reset(); waits = true; ptsRate = r; ptsOf = id; }
  else { waits = false; before.reset(); pts.reset(); }
  back = view && src === null && ofRate(r, avg) ? backFor(shownSpan) : 0;
  core({ k: 'view', v: id, rate: view && src === null ? r : 0, avg, keep: now.keep && now.keep + LATE, back });
}
/** The values changed, the raw samples did not: what is read from them is read again. */
export function drawAgain() { store.clear(); exact.clear(); waiting.length = 0; openView(); zoomRev.value++; }
/** New points at the chosen rate from the core. */
function points(m: Batch) {
  // The set on screen goes on while the new one is filled: without it the newest part was the history's 10 kSPS.
  if (m.prev && waits && m.prev.v === beforeOf && view?.src === null) { if (m.prev.cut) before.reset(); addPts(before, m.prev.t, m.prev.y, m.prev.n); }
  if (!view || view.src !== null || !m.vt || !m.vy || m.v !== view.id) return;
  if (m.vcut) pts.reset(); // the history stands before a cut
  if (m.vn && !m.vfill) { waits = false; before.reset(); }
  addPts(pts, m.vt, m.vy, m.vn);
}
function addPts(to: ViewPts, t: Float64Array, y: Float32Array, n: number) {
  for (let k = 0, o = 0; k < n; k++, o += 7) {
    if (!y[o + 6]) to.add(t[k], y[o], y[o + 1], y[o + 2], y[o + 3], y[o + 4], y[o + 5]);
    else if (y[o + 6] === 3) to.add(t[k], NaN, NaN, y[o + 2], y[o + 3], NaN, NaN); // only the voltage
  }
}
/** The columns the live plot draws. A rate under 400 kSPS with Mean or Off draws the samples of that rate and nothing else
 *  (owner 12-29: no peak higher than its highest sample, the same at every zoom). Min/max and 400 kSPS draw the raw
 *  extremes: the history, and the finer points over it. The statistics always come from the history, which holds every
 *  sample. The result is used again two calls later. */
const spare: (Window | undefined)[] = [undefined, undefined]; let turn = 0;
export function plotCols(t0: number, t1: number, n: number, still = false, stats = true): Window {
  const rate0 = liveRate.peek(), avg0 = liveAvg.peek(), picked = ofRate(rate0, avg0);
  shownSpan = t1 - t0;
  const w = movedCols(t0, t1, n, spare[turn ^= 1], stats), d = drawn(t1 - t0, n, rate0, avg0);
  // A view that stands still is read by itself (zoomIn): the points that follow the stream stay as they are for it.
  const own = still && d.raw;
  if (!own && (d.rate !== now.rate || d.avg !== now.avg || d.keep > now.keep || (back > 0 && t1 - t0 + 1 > back && !still))) { now = d; openView(); }
  spare[turn] = w;
  const step = put(w, t0, t1, n, own, still, picked);
  zoomIn(t0, t1, n, w, still, d, step);
  return w;
}
/** The points over the history's columns, or in their place. Returns the samples between the points drawn at t0. */
function put(w: Window, t0: number, t1: number, n: number, own: boolean, still: boolean, picked: boolean, beside = false): number {
  const src = view?.src ?? null, p = !view ? null : src !== null ? (own ? null : means[src + 1]) : waits ? before : pts;
  // Before the first sample there is nothing finer to read.
  const rate = src !== null ? now.rate : waits ? beforeRate : ptsRate, a = Math.max(t0 * SPS, born + SPS / rate), step = p ? p.step(a, SPS / rate) : Infinity;
  if (picked) for (const c of [w.amps, w.volts, w.watts]) { c.mn.fill(NaN); c.mx.fill(NaN); }
  // Where the core has no points of the rate, or not yet: the 10 kSPS means the history holds, never nothing.
  if (picked && src === null) means[0].draw(t0, t1, n, w.amps, w.volts, w.watts, false, SPS / BASE_RATE, w.gaps, beside);
  // Points that follow the stream are gone sooner than the history: then that is finer.
  if (p && (picked || src !== null || !still || step < histStep(a))) p.draw(t0, t1, n, w.amps, w.volts, w.watts, waits, now.raw ? 0 : SPS / rate, w.gaps, beside);
  return src !== null || picked ? step : Math.min(step, histStep(a));
}
/** The lowest and highest the plot draws of t0 to t1: what the strip, the scale, the peaks and the references read. */
export function shownCols(t0: number, t1: number, n: number, least = 8): Window {
  const w = windowCols(t0, t1, n, undefined, false, least);
  if (ofRate(liveRate.peek(), liveAvg.peek())) put(w, t0, t1, n, false, false, true, true);
  return w;
}

/* A view that stands still shows the picked rate as far back as raw samples are held: the live rows are 0.1 ms, older
   ones 1 ms, so the visible part is read again from the raw bytes (engine/live/detail.ts). */
const store = new ZoomStore();
let pinned: [number, number] | null = null, beforeRate = 0;
/** Counts up when a zoom or a selection was read: what shows it draws again. */
export const zoomRev = signal(0);
/** Samples per drawn point where the raw samples are gone and the zoom needs them, else 0. */
export const coarse = signal(0);
const PIN_MAX = RAW_HOLD;
/** Raw samples held, seconds: from here on, and the part a still view keeps longer. */
let rawFrom = 0, rawKept: [number, number] | null = null;
const rawAt = (t: number) => t >= rawFrom || (!!rawKept && t >= rawKept[0] && t <= rawKept[1]);

/** Samples between the points of the history at `a`. */
export function histStep(a: number): number {
  if (holds(-1, a)) return SPS / BASE_RATE;
  return levels.find((_, k) => holds(k, a))?.per ?? levels[levels.length - 1].per;
}
/** Shortest window that may start at `t0`, seconds: where the raw samples are gone the zoom stops at the depth the
 *  history still has, one point a column. */
export const deepest = (t0: number, n: number) => (rawAt(t0) ? WIN_MIN : Math.max(WIN_MIN, histStep(t0 * SPS) * n / SPS));
/** Start of the raw samples, seconds. */
export const rawStart = () => rawFrom;
function pin(at: [number, number] | null) {
  if (pinned?.[0] === at?.[0] && pinned?.[1] === at?.[1]) return;
  pinned = at; core({ k: 'pin', at });
}
/** The view stands still. */
let stands = false;
/** Time under the pointer in a still view: the samples around it are read ahead. */
let pointer: number | null = null;
export const pointAt = (t: number | null) => { pointer = t; };
function read(q: Ask, ahead: boolean) {
  const id = linkId;
  coreBins({ t0: q.t0, t1: q.t1, per: q.per, rate: q.rate, avg: q.avg, ahead }).then(
    r => store.answer(q, id, r.late ? 'late' : r.failed ? 'failed' : r.bins ? 'read' : 'gone', r.bins, performance.now()),
    () => store.answer(q, id, 'failed', null, performance.now())).finally(() => { zoomRev.value++; });
}
/** `d`: what the view shows, `step`: samples between the points already in the columns. */
function zoomIn(t0: number, t1: number, n: number, w: Window, still: boolean, d: Drawn, step: number) {
  stands = still;
  if (!still || linkId < 0) { if (pinned) pin(null); if (coarse.peek()) coarse.value = 0; return; }
  // Everything looked at since the view was held stays, so zooming out again still finds it.
  const at: [number, number] = pinned ? [Math.min(pinned[0], t0), Math.max(pinned[1], t1)] : [t0, t1];
  if (at[1] - at[0] <= PIN_MAX) pin(at);
  const a = t0 * SPS, v = { id: linkId, t0, t1, n, rate: d.rate, avg: d.avg, raw: d.raw, step: d.raw ? histStep(a) : step }, z = store.pick(v);
  if (z.layer && z.layer.bins.per < step) lay(z.layer.bins, a, (t1 - t0) * SPS / n, n, w);
  let gone = 0;
  if (!z.enough) {
    const q = store.want(v, performance.now(), nowS());
    if (q) read(q, false);
    if (store.isGone(v) && step > SPS / d.rate) gone = step;
  } else if (z.layer && z.layer.bins.from > t0) gone = histStep(a);
  if (!isFinite(gone)) gone = histStep(a);
  if (coarse.peek() !== gone) coarse.value = gone;
  const q = pointer === null || !d.raw ? null : store.around(linkId, pointer, nowS());
  if (q) read(q, true);
}
export const zoomBusy = () => store.busy();
/** Figures over every sample of a span of the live history. The rows give them at once; where a row is a large part of
 *  the span they are read again from the raw samples, and replace the first ones when they are there. */
const SPAN_MAX = 4, WAIT_MAX = 12, exact = new Map<string, Window['stats'] | null>();
let exactOf = -1;
export function spanStats(t0: number, t1: number): Window['stats'] {
  zoomRev.value;
  const w = windowCols(t0, t1, 1).stats;
  if (exactOf !== linkId) { exact.clear(); waiting.length = 0; exactOf = linkId; }
  if (!(t1 - t0 <= SPAN_MAX) || t1 > nowS() || (t1 - t0) * SPS > 1000 * (holds(-1, t0 * SPS) ? SPS / BASE_RATE : SPS / 1000)) return w;
  if (!stands && t1 > nowS() - 0.5) return w; // the following view: another span with every frame
  const key = `${t0}|${t1}`, got = exact.get(key);
  if (got !== undefined) return got ?? w;
  if (exact.size > 200) exact.clear();
  exact.set(key, null);
  // A selection being drawn changes every move: it is read once it rests, the newest first.
  waiting.unshift([key, t0, t1]);
  if (waiting.length > WAIT_MAX) exact.delete(waiting.pop()![0]);
  clearTimeout(spanTimer); spanTimer = setTimeout(nextSpan, 120);
  return w;
}
const waiting: [string, number, number][] = []; let spanTimer: ReturnType<typeof setTimeout> | undefined, spanBusy = false;
function nextSpan() {
  const q = spanBusy ? undefined : waiting.shift(); if (!q) return;
  const id = linkId; spanBusy = true;
  coreSpan(q[1], q[2]).then(f => { if (id === linkId && f) { exact.set(q[0], f); zoomRev.value++; } }, () => { /* link closed */ })
    .finally(() => { spanBusy = false; nextSpan(); });
}

/** Events of the live stream for the left pane (screen 27): range changes, output, faults. Newest last. */
export type EvKind = 'range' | 'output' | 'trigger' | 'fault' | 'event';
export interface LiveEvent { t: number; at: number; text: string; warn?: boolean; kind: EvKind }
export const events = signal<LiveEvent[]>([]);
export function addEvent(text: string, warn = false, t = nowS(), kind: EvKind = 'event') {
  addEvents([{ t, at: Date.now(), text, warn, kind }]);
}
const EVENTS = 400;
/** All of a batch at once: a list for each range change took as long as the rows themselves. */
function addEvents(more: LiveEvent[]) {
  if (!more.length) return;
  const e = [...events.peek(), ...more]; let over = e.length - EVENTS;
  // Range changes come many times a second: they make room first, so the rare events stay.
  events.value = over > 0 ? e.filter(x => !(x.kind === 'range' && over > 0 && over--)).slice(-EVENTS) : e;
}
/** Each loss of the live stream as a line of the log. */
let lossLog = new LossLog(), lossLine: LiveEvent | null = null;
function losses(m: Batch) {
  for (const p of m.pauses ?? []) lossLog.pause(p);
  if (!m.loss) return;
  const l = lossLog.loss(m.loss.t, m.loss.n, Date.now()), e = events.peek(), i = l.more && lossLine ? e.lastIndexOf(lossLine) : -1;
  if (i >= 0) { lossLine = { ...lossLine!, text: l.text }; const line = lossLine; events.value = e.map((x, k) => (k === i ? line : x)); }
  else { addEvent(l.text, true, l.t); lossLine = events.peek()[events.peek().length - 1]; }
}
let prevRange = -1;
const RN = ['LOW', 'MID', 'HIGH'];

/** Seconds kept by "Keep last", and the longest part one dock tab reads. */
export const RAW_KEEP = 30;
let tot: Float64Array = new Float64Array(16), cnt: Float64Array = new Float64Array(11), linkId = -1;
let bytesIn = 0, frames = 0, rateT = performance.now();

/** Time of the first row of this history, samples. */
let born = 0;
let drawing = false;
/** Open the link for this build (or `target`: 'demo' or a host name) and start the live view. A link already open
 *  is closed first. The same unit goes on after its history with a gap, another one starts a new one. */
let gen = 0;
/** Another number with every other unit, the same over a new link to the same one. */
export let unitNo = 0;
export async function start(target?: string, again = false, wait?: number): Promise<boolean> {
  const g = ++gen;
  if (!again) linkLost.value = null;
  try {
    stopStream?.(); stopStream = null;
    link.value?.close(); link.value = null;
    // The old history stays on screen until the new link is open.
    const l = await openLink(target, wait);
    if (g !== gen) { l.close(); return false; }
    linkId = l.id;
    if (!l.kept) { // another unit: its times do not line up
      if (rec.peek()) void stopRecording();
      first = -Infinity; base = NaN; viewT = 0; bestNow = bestLast = -Infinity; liveClock.reset(); trigAgain(); unitNo++;
      liveOwn.length = 0; liveRelays.length = 0; ring.count = 0; ring.head = 0; since.clear(Date.now()); roll.forget(); for (const L of levels) L.reset(); for (const p of means) p.reset(); rawFrom = 0; rawKept = null;
      tot.fill(0); cnt.fill(0); prevRange = -1; events.value = []; lossLine = null; lossLog = new LossLog(); (globalThis as { __paLoss?: unknown }).__paLoss = lossLog.all; /* read by the page tests */ clearCounts();
    }
    linkError.value = null;
    link.value = l; readAt = 0; store.clear(); openView();
    hadData = false;
    // Desktop: the window pulls the bytes from Rust and hands them to the core.
    // It judges silence itself too: the core judges the other links where their bytes arrive.
    const quiet = l.kind === 'desktop' ? silence(() => lost(l.id)) : null;
    const un = l.onStream(b => { quiet?.seen(); recordBytes(b, desktopRecChunk()); core({ k: 'bytes', id: l.id, b }, [b.buffer]); });
    // A hidden window does not pull: that is no silence of the unit.
    const held = quiet && setInterval(() => { if (document.hidden) quiet.seen(); }, 250);
    stopStream = () => { un(); quiet?.stop(); if (held) clearInterval(held); };
    if (!drawing) { drawing = true; nextFrame(draw); }
    return true;
  } catch (e) {
    linkError.value = (e as Error).message;
    return false;
  }
}
/** The unit whose link broke, while the app tries to reach it again. */
export const linkLost = signal<string | null>(null);
/** Whether this link gave any bytes. A unit that restarts says no goodbye: silence tells (link/silence.ts). */
let hadData = false;
const RETRY_MS = 1500;
function lost(id: number) {
  const l = link.peek(); if (!l || l.kind === 'demo' || l.id !== id) return;
  const where = l.where, first = hadData;
  // The page joins the stream again itself, so a recording goes on after a gap of the real length. In the desktop app
  // the file belongs to the link.
  if (rec.peek() && l.kind === 'desktop') void stopRecording();
  stopStream?.(); stopStream = null; l.close(); link.value = null;
  if (first) { addEvent('Link lost', true); showToast('Link lost. Reconnecting.', 5000, { kind: 'error' }); }
  void reconnect(where, first ? 'Link lost. Reconnecting.' : 'No samples from the unit. Trying again.');
}
sinks.lost = lost;
/** Try a unit until it answers or another link is opened. */
export async function reconnect(where: string, why = 'No link to the unit. Trying again.') {
  linkLost.value = where; linkError.value = why;
  // A unit that restarts drops a call without a word: short tries first, long ones for a unit with a full line.
  for (let wait = 0, most = 2000; ; wait = RETRY_MS, most = Math.min(12_000, most * 1.3)) { // at once first: every moment without a link is a gap
    await new Promise(r => setTimeout(r, wait));
    if (linkLost.peek() !== where || link.peek()) return;
    if (await start(where, true, most)) { const u = await import('./unit'); await u.refresh(); u.startPoll(); return; }
    if (linkLost.peek() === where) linkError.value = linkError.peek() === TAKEN ? `${TAKEN} Trying again.` : why;
  }
}
/** Close the link. The live view stops; recordings already open stay. */
export function disconnect() {
  gen++; linkLost.value = null;
  if (rec.peek()) void stopRecording();
  stopStream?.(); stopStream = null;
  link.value?.close(); link.value = null; linkError.value = 'Disconnected.';
}

sinks.rows = m => {
  if (m.id === linkId) { // the last rows of a link that broke too
    if (m.bytes && link.peek()) {
      bytesIn += m.bytes;
      if (!hadData) { hadData = true; if (linkLost.peek()) { linkLost.value = null; showToast('Connected again.', 2500, { kind: 'ok' }); } }
    }
    tot = m.tot; if (tot[9] < seen) clearCounts(); seen = tot[9]; cnt = m.cnt; uncorrected.value = m.unc;
    rawFrom = m.rawFrom; rawKept = m.rawKept; losses(m); land(m.rows, m.n); points(m); if (m.own) addOwn(liveOwn, m.own); if (m.relays) addRelays(liveRelays, m.relays); if (m.edges) trigEdges(m.edges); if (m.timed) trigTimed(m.timed); void trigTick();
  }
  core({ k: 'back', rows: m.rows, vt: m.vt, vy: m.vy }, m.vt && m.vy ? [m.rows.buffer, m.vt.buffer, m.vy.buffer] : [m.rows.buffer]);
};
sinks.raw = (id, b) => { if (id === linkId) recordBytes(b); };
sinks.restart = () => { const l = link.peek(); if (l) { const w = l.kind === 'demo' ? 'demo' : l.where; link.value = null; void start(w, true); } };
/** Desktop recordings use the bytes the window pulls itself. */
const recording = computed(() => (!!rec.value || !!rawTap.value) && link.value?.kind !== 'desktop');
effect(() => core({ k: 'rec', on: recording.value }));

/** Avg, Min and Max of the big figures, since their reset. */
export const since = new Since();
/** What is shown of it: read with every new reading, so average, lowest, highest and the figure change together. */
export const sinceNow = signal({ v: since.get('v'), a: since.get('a'), p: since.get('p') });
const readSince = () => { sinceNow.value = { v: since.get('v'), a: since.get('a'), p: since.get('p') }; };
export function resetSince(k: SinceQ, what: SinceFig | 'all') { since.reset(k, what, Date.now()); readSince(); }
/** Counts the readings. */
export const readTick = signal(0);
/** New rows into the history. */
const was = [0, 0, 0];
function land(rows: Float64Array, n: number) {
  const seen: LiveEvent[] = [];
  for (let k = 0; k < n; k++) {
    const o = k * ROW, h = ring.head; if (!ring.count) born = rows[o];
    ring.t[h] = rows[o]; ring.a[h] = rows[o + 1]; ring.amin[h] = rows[o + 2]; ring.amax[h] = rows[o + 3];
    ring.v[h] = rows[o + 4]; ring.vmin[h] = rows[o + 5]; ring.vmax[h] = rows[o + 6];
    const kind = rowKind(rows[o + 7], rows[o + 12], rows[o + 8]);
    ring.gaps[h] = Math.trunc(rows[o + 7]); ring.kind[h] = kind; ring.range[h] = rows[o + 8];
    ring.p[h] = rows[o + 9]; ring.pmin[h] = rows[o + 10]; ring.pmax[h] = rows[o + 11]; ring.n[h] = rows[o + 12];
    ring.lostN[h] = rows[o + 13]; ring.skipN[h] = rows[o + 14]; ring.unmeasN[h] = rows[o + 15]; ring.fillA[h] = rows[o + 16]; ring.fillP[h] = rows[o + 17];
    ring.cov[h] = rows[o + 12] + rows[o + 13] + rows[o + 14] + rows[o + 15] - Math.abs(ring.gaps[h]);
    ring.head = (h + 1) % RING;
    if (ring.count < RING) ring.count++;
    for (let k = 0; k < 3; k++) was[k] = levels[k].head;
    for (const L of levels) L.add(rows[o], rows[o + 1], rows[o + 2], rows[o + 3], rows[o + 4], rows[o + 5], rows[o + 6], ring.gaps[h], kind, rows[o + 8], rows[o + 9], rows[o + 10], rows[o + 11], rows[o + 12], rows[o + 13], rows[o + 14], rows[o + 15], rows[o + 16], rows[o + 17]);
    meanPt(means[0], ring, h, ring.n[h]);
    for (let k = 0; k < 3; k++) { const L = levels[k]; if (L.head !== was[k]) meanPt(means[k + 1], L, was[k], L.cnt[was[k]]); }
    if (rows[o + 11] > wattsTop || wattsTop !== wattsTop) { wattsTop = rows[o + 11]; topRange = rows[o + 8]; }
    const g = rows[o + 7], nn = rows[o + 12];
    if (nn > 0 || onlyV(g, nn, rows[o + 4], rows[o + 5], rows[o + 6])) since.add('v', rows[o + 4], rows[o + 5], rows[o + 6], nn);
    if (nn > 0) { since.add('a', rows[o + 1], rows[o + 2], rows[o + 3], nn, rows[o + 8]); since.add('p', rows[o + 9], rows[o + 10], rows[o + 11], nn, rows[o + 8]); }
    trigRow(rows[o] / SPS, rows[o + 2], rows[o + 3], rows[o + 5], rows[o + 6], rows[o + 10], rows[o + 11], g > 0 || (g < 0 && trigSrc() !== 'V'));
    if (!kind && rows[o + 8] !== prevRange) {
      if (prevRange >= 0 && rows[o + 8] >= 0) seen.push({ t: rows[o] / SPS, at: Date.now(), text: `Range ${RN[prevRange]} to ${RN[rows[o + 8]]}`, warn: false, kind: 'range' });
      prevRange = rows[o + 8];
    }
  }
  addEvents(seen);
}

/** Between two drawings: state/pace.ts. */
let cost = 0;
let drawnAt = 0, first = -Infinity, lateSince = 0;
/** Seconds the newest row is late against the quickest one of this link (the two clocks may drift by 100 ppm). */
export let behind = 0;
function lateness(now: number, end: number, dt: number) {
  const lead = end - now;
  first = Math.max(first - 1e-4 * dt, lead); behind = first - lead;
  // Late for 5 s although drawing gave way: the way here has become longer, that is not ours.
  if (behind < LATE_S) lateSince = now; else if (now - lateSince > 5) { first = lead; lateSince = now; }
}
const pace = () => paceFor(behind, cost);
(globalThis as { __paPace?: unknown }).__paPace = () => [behind, cost, pace()]; // read by the page tests
function draw() {
  const at = performance.now(); // a popped out window counts its frames from another start
  if (at - drawnAt < pace() - 2) { nextFrame(draw); return; }
  drawnAt = at;
  moveView();
  if (link.peek()) {
    if (performance.now() - readAt >= 100) counters.value = { frames: cnt[0], bad: cnt[3], lost: cnt[4], away: cnt[10] ?? 0, resync: cnt[5], seqGap: cnt[6], valid: tot[9], drop: cnt[8], blank: cnt[9] };
    // One reading every readAvg seconds, 30 a second on screen at most. Everything on screen changes with it, except the range: 10 a second.
    const every = Math.max(33, readAvg.peek() * 1000), isDue = at - readingAt >= every - 4 || !(shown.volts === shown.volts);
    if (isDue) {
      readingAt = at - readingAt < every * 2 ? readingAt + every : at;
      shown = { ...figures(), ...summed(), gapPoints: tot[7], ampsMean: tot[0], wattsMean: tot[9] > 0 ? tot[8] : NaN, wattsMax: wattsTop, maxAt: topAt, maxRange: topRange };
      readSince(); readTick.value++;
    }
    if (isDue || performance.now() - readAt >= 100) { readAt = performance.now(); const l = lastOk(true); readout.value = { ...shown, range: l < 0 ? -1 : ring.range[l] }; }
    frameTick.value++;
  }
  cost += (performance.now() - at - cost) * 0.1;
  frames++;
  const now = performance.now();
  if (now - rateT >= 1000) { rates.value = { bytes: bytesIn * 1000 / (now - rateT), fps: frames * 1000 / (now - rateT) }; bytesIn = 0; frames = 0; rateT = now; }
  // Slowed down it does not wake for the frames between.
  const p = pace();
  if (p > 20) setTimeout(() => nextFrame(draw), p - 12); else nextFrame(draw);
}

/** The big figures: the mean of every valid sample of the last `readAvg` seconds. */
let readAt = 0, readingAt = 0, seen = 0, wattsTop = NaN, topRange = -1, topAt = Date.now(), shown = { volts: NaN, amps: NaN, watts: NaN, range: -1, fine: -1, coulombs: 0, joules: 0, meanQ: 0, gapPoints: 0, ampsMean: NaN, wattsMean: NaN, wattsMax: NaN, maxAt: 0, maxRange: -1 };
/** Finest range among the rows with a current in the `span` samples up to row `last`. */
function finest(last: number, span: number) {
  let f = NONE;
  for (let k = 0, i = last; k < ring.count && ring.t[last] - ring.t[i] <= span; k++, i = (i + RING - 1) % RING) if (ring.n[i] > 0 && ring.range[i] >= 0 && ring.range[i] < f) { f = ring.range[i]; if (!f) break; }
  return f === NONE ? -1 : f;
}
function figures(): { volts: number; amps: number; watts: number; range: number; fine: number } {
  const last = lastOk(), lastV = lastOk(true), span = readAvg.peek() * SPS;
  const volts = lastV < 0 ? NaN : voltsOfLast(ring, lastV, span);
  if (last < 0) return { volts, amps: NaN, watts: NaN, range: lastV < 0 ? -1 : ring.range[lastV], fine: -1 };
  const m = meanOfLast(ring, last, span);
  return { volts, amps: m.amps, watts: m.watts, range: ring.range[last], fine: finest(last, span) };
}

/** Newest row without a gap, -1 if none. `volts`: a voltage is enough. */
function lastOk(volts = false): number {
  for (let k = 0; k < Math.min(ring.count, 64); k++) { const i = (ring.head + RING - 1 - k) % RING; if ((!ring.gaps[i] && ring.n[i] > 0) || (volts && ring.gaps[i] < 0)) return i; }
  return -1;
}

/** Where the live history begins, seconds: 0 until its oldest part is gone, 36.4 h after the start. */
export function heldFrom(): number { const L = levels[levels.length - 1]; return L.count < L.size ? 0 : Math.floor(L.oldest() / L.per) * L.per / SPS; }
/** Time of the newest row, in seconds. */
export const nowS = () => (ring.count ? ring.t[(ring.head + RING - 1) % RING] / SPS : 0);
/** Where the live plot ends: the newest data less a short delay, moved by the clock. Data lands in uneven lots, and a
 *  plot that jumped to the newest row each frame stood still and leapt (0 to 120 ms steps). The trace itself is never
 *  altered, and when data stops for longer than the delay the plot stops with it. */
const VIEW_LAG = 0.08, SLEW = 0.005, SNAP = 0.25;
let viewT = 0, viewAt = 0, base = NaN, bestNow = -Infinity, bestLast = -Infinity, bestAt = 0;
export const viewS = () => viewT;
function moveView() {
  const now = performance.now() / 1000, end = nowS(), lead = end - now, dt = now - viewAt;
  viewAt = now;
  if (end) lateness(now, end, Math.min(dt, 1)); else first = -Infinity;
  if (!end) { viewT = 0; base = NaN; bestNow = bestLast = -Infinity; return; }
  // The quickest arrival of the last 1 to 2 s ties the unit's clock to this one.
  liveClock.add(end, performance.now(), Date.now());
  if (now - bestAt > 1) { bestLast = bestNow; bestNow = lead; bestAt = now; } else if (lead > bestNow) bestNow = lead;
  const best = Math.max(bestNow, bestLast);
  if (!(Math.abs(best - base) < SNAP)) { base = best; viewT = Math.max(0, Math.min(end, now + base - VIEW_LAG)); return; }
  base += Math.max(-SLEW * dt, Math.min(SLEW * dt, best - base));
  viewT = Math.min(end, Math.max(viewT, now + base - VIEW_LAG));
}
export const bufferFill = () => ring.count / RING;

export interface Window {
  amps: Cols; volts: Cols; watts: Cols; range: Int8Array; gaps: Uint8Array; /** state/lay.ts */ before?: [number, number];
  /** `dur`: seconds covered by valid samples and the unit's short pauses, so charge and energy never use time that
   *  holds no data. */
  /** Each [mean, min, max] over the raw samples behind the rows: means are sum(row mean * valid count) / sum(valid
   *  count), p is the mean of v*i per sample. `n` valid samples, `gaps` gap points (excluded, counted).
   *  `lost`, `skipped`, `unmeasured`: every sample without a value once, the short pauses too. */
  stats: { a: [number, number, number]; v: [number, number, number]; p: [number, number, number]; dur: number; n: number; gaps: number; lost: number; skipped: number; unmeasured: number; q: number; e: number; /** Finest range a current in it was measured in, -1 none. */ fine: number };
}

const newCols = (n: number): Cols => ({ mn: new Float64Array(n).fill(NaN), mx: new Float64Array(n).fill(NaN), av: new Float64Array(n) });
/** Samples in each column, for its mean. */
let colN = new Float64Array(0);

/** First of the `count` rows, oldest first, whose time is `x` samples or later. */
function lower(t: Float64Array, head: number, count: number, size: number, x: number) {
  let a = 0, b = count;
  while (a < b) { const m = (a + b) >> 1; if (t[(head + size - count + m) % size] < x) a = m + 1; else b = m; }
  return a;
}
/** The range of the last live row that starts before `t0` (seconds), -1 none, and how long a row is there, seconds. */
export function rangeBefore(t0: number): [number, number] {
  const a = t0 * SPS; let k = -1;
  while (k < levels.length - 1 && !holds(k, a)) k++;
  const L = k < 0 ? null : levels[k], q = L ?? ring, size = L ? L.size : RING, i = lower(q.t, q.head, q.count, size, a), row = (L ? L.per : SPS / BASE_RATE);
  if (!i) return [-1, row / SPS];
  const j = (q.head + size - q.count + i - 1) % size;
  return [a - q.t[j] <= 2 * row ? q.range[j] : -1, row / SPS];
}
const sum = { fa: new KSum(), fp: new KSum(), a: new KSum(), v: new KSum(), p: new KSum(), n: new KSum(), k: 0, gaps: 0, lost: 0, skip: 0, unmeas: 0, fine: NONE };

/** The exact sums are formed only when they are shown: with every frame they took a quarter of a core. */
/** Add the rows of the live ring (`L` null) or a level with a time from `a` up to `b` samples. */
let counting = true;
/** The same figures for each kept column, while those are read. */
let tally: Tally | null = null;
function scan(L: Level | null, a: number, b: number, w: Window, s0: number, perCol: number, n: number) {
  const q = L ?? ring, size = L ? L.size : RING, st = w.stats, cnt = L ? L.cnt : ring.n, gapN = L ? L.gapN : ring.gaps, y = tally;
  const from = lower(q.t, q.head, q.count, size, a), base = q.head + size - q.count;
  const hole = Math.max(HOLE, 1.9 * (L?.per ?? 0)); let was = from > 0 ? q.t[(base + from - 1) % size] : NaN;
  for (let j = from; j < q.count; j++) {
    const i = (base + j) % size, t = q.t[i];
    if (t - was >= hole) markHole(w.gaps, was - s0, t - s0, perCol);
    was = t;
    if (t >= b) break;
    const c = Math.max(0, Math.min(n - 1, Math.floor((t - s0) / perCol)));
    const kind = L ? L.gaps[i] : ring.kind[i];
    if (kind) { mark(w.gaps, c, kind, !gapN[i]); if (y) y.gaps[c] += Math.abs(gapN[i]); else if (counting) sum.gaps += Math.abs(gapN[i]); }
    if (L ? !L.ok[i] && L.vm[i] === L.vm[i] : onlyV(q.gaps[i], cnt[i], q.v[i], q.vmin[i], q.vmax[i])) { // the voltage goes on
      if (q.range[i] > w.range[c]) w.range[c] = q.range[i];
      mm(w.volts, c, q.vmin[i], q.vmax[i]);
      if (!y) { if (q.vmin[i] < st.v[1]) st.v[1] = q.vmin[i]; if (q.vmax[i] > st.v[2]) st.v[2] = q.vmax[i]; }
    }
    if (y) { y.k[c] += q.cov[i]; y.lost[c] += q.lostN[i]; y.skip[c] += q.skipN[i]; y.unmeas[c] += q.unmeasN[i]; y.fa[c] += q.fillA[i]; y.fp[c] += q.fillP[i]; }
    else if (counting) { sum.k += q.cov[i]; sum.lost += q.lostN[i]; sum.skip += q.skipN[i]; sum.unmeas += q.unmeasN[i]; sum.fa.add(q.fillA[i]); sum.fp.add(q.fillP[i]); }
    const nn = cnt[i];
    if (!(nn > 0)) continue; // a row with no valid sample adds nothing
    const amn = q.amin[i], amx = q.amax[i], vmn = q.vmin[i], vmx = q.vmax[i], pmn = q.pmin[i], pmx = q.pmax[i];
    // Drawn with a gap in it too: its valid samples are real.
    mm(w.amps, c, amn, amx); mm(w.volts, c, vmn, vmx); mm(w.watts, c, pmn, pmx); if (q.range[i] > w.range[c]) w.range[c] = q.range[i];
    // A row over the edge of a column counts in each by its part: whole in one of them, the means went up and down with the zoom.
    const x = (t - s0) / perCol, len = (q.cov[i] || nn) / perCol, last = Math.min(n - 1, Math.floor(x + len - 1e-9));
    for (let k = c; k <= Math.max(c, last); k++) {
      const part = last > c ? nn * (Math.min(x + len, k + 1) - Math.max(x, k)) / len : nn; if (!(part > 0)) continue;
      colN[k] += part; w.amps.av![k] += q.a[i] * part; w.volts.av![k] += q.v[i] * part; w.watts.av![k] += q.p[i] * part;
    }
    if (!counting && !y) continue;
    const fl = L ? L.fine[i] : ring.range[i];
    if (y) { if (fl >= 0 && fl < y.fine[c]) y.fine[c] = fl; y.a[c] += q.a[i] * nn; y.v[c] += q.v[i] * nn; y.p[c] += q.p[i] * nn; y.n[c] += nn; continue; }
    if (fl >= 0 && fl < sum.fine) sum.fine = fl;
    sum.a.add(q.a[i] * nn); sum.v.add(q.v[i] * nn); sum.p.add(q.p[i] * nn); sum.n.add(nn);
    if (amn < st.a[1]) st.a[1] = amn; if (amx > st.a[2]) st.a[2] = amx;
    if (vmn < st.v[1]) st.v[1] = vmn; if (vmx > st.v[2]) st.v[2] = vmx;
    if (pmn < st.p[1]) st.p[1] = pmn; if (pmx > st.p[2]) st.p[2] = pmx;
  }
}
const holds = (k: number, a: number) => { const q = k < 0 ? ring : levels[k], size = k < 0 ? RING : levels[k].size; return q.count < size || q.t[(q.head + size - q.count) % size] <= a; };

/** Rows from `a` up to `b` samples: whole bins from level `k`, the two ends from the finer ones, so every row in the
 *  span counts once and none outside it. Only where the finer rows are gone does a whole bin stand for its part. */
function cover(k: number, a: number, b: number, w: Window, s0: number, perCol: number, n: number) {
  if (!(b > a)) return;
  if (k < 0) { scan(null, a, b, w, s0, perCol, n); return; }
  const L = levels[k], fine = holds(k - 1, a);
  const lo = fine ? Math.ceil(a / L.per) * L.per : a, hi = Math.min(Math.floor(b / L.per) * L.per, L.open());
  if (!(hi > lo)) { cover(k - 1, a, b, w, s0, perCol, n); return; }
  if (fine) cover(k - 1, a, lo, w, s0, perCol, n);
  scan(L, lo, hi, w, s0, perCol, n);
  cover(k - 1, hi, b, w, s0, perCol, n);
}

/** Bin the rows between t0 and t1 (seconds) into `n` pixel columns, with mean/min/max over the window. `into`: a
 *  window of the same width to fill again. */
/** `least`: rows a column holds at least, where the history has them so fine. */
export function windowCols(t0: number, t1: number, n: number, into?: Window, stats = true, least = 8): Window {
  let w = into;
  if (w && w.range.length === n) {
    for (const c of [w.amps, w.volts, w.watts]) { c.mn.fill(NaN); c.mx.fill(NaN); c.av!.fill(0); }
    w.range.fill(-1); w.gaps.fill(0);
  } else w = newWindow(n);
  w.stats = noStats();
  const a = t0 * SPS, b = Math.floor(t1 * SPS) + 1, span = (t1 - t0) * SPS;
  if (!(span > 0)) return w;
  // The coarsest level that still has 8 rows per column, then coarser while it no longer reaches back to t0.
  let k = levels.length - 1;
  while (k >= 0 && span / levels[k].per < least * n) k--;
  while (k < levels.length - 1 && !holds(k, a)) k++;
  clearSum();
  if (colN.length < n) colN = new Float64Array(n); else colN.fill(0);
  counting = stats; cover(k, a, b, w, a, span / n, n); counting = true;
  return finish(w, n, stats);
}
const newWindow = (n: number): Window => ({ amps: newCols(n), volts: newCols(n), watts: newCols(n), range: new Int8Array(n).fill(-1), gaps: new Uint8Array(n), stats: null as never });
const noStats = (): Window['stats'] => ({ a: [NaN, Infinity, -Infinity], v: [NaN, Infinity, -Infinity], p: [NaN, Infinity, -Infinity], dur: 0, n: 0, gaps: 0, lost: 0, skipped: 0, unmeasured: 0, q: 0, e: 0, fine: -1 });
function clearSum() {
  for (const k of [sum.fa, sum.fp, sum.a, sum.v, sum.p, sum.n]) k.s = k.c = 0;
  sum.k = sum.gaps = sum.lost = sum.skip = sum.unmeas = 0; sum.fine = NONE;
}
/** The means of the columns and the figures of the whole, from what was read. */
function finish(w: Window, n: number, stats: boolean): Window {
  const s = w.stats;
  for (const c of [w.amps, w.volts, w.watts]) for (let i = 0; i < n; i++) c.av![i] /= colN[i];
  settle(w.gaps, c => w.volts.mn[c] !== w.volts.mn[c]);
  if (!stats) return w;
  const wn = sum.n.get();
  if (wn > 0) { s.a[0] = sum.a.get() / wn; s.v[0] = sum.v.get() / wn; s.p[0] = sum.p.get() / wn; s.dur = sum.k / SPS; s.n = wn; }
  s.q = (sum.a.get() + sum.fa.get()) / SPS; s.e = (sum.p.get() + sum.fp.get()) / SPS;
  s.gaps = sum.gaps; s.lost = sum.lost; s.skipped = sum.skip; s.unmeasured = sum.unmeas; s.fine = sum.fine === NONE ? -1 : sum.fine;
  return w;
}

/** The figures of each kept column. */
interface Tally { a: Float64Array; v: Float64Array; p: Float64Array; n: Float64Array; k: Float64Array; gaps: Float64Array; lost: Float64Array; skip: Float64Array; unmeas: Float64Array; fa: Float64Array; fp: Float64Array; fine: Int8Array }
/** The columns of the plot from the frame before, with the rows that came since (state/roll.ts). */
let slots: { w: Window; n: Float64Array<ArrayBuffer>; y: Tally } | null = null, keptFrom = 0, keptTo = 0;
const roll = new Roll(cap => {
  const z = () => new Float64Array(cap), w: Window = { amps: newCols(cap), volts: newCols(cap), watts: newCols(cap), range: new Int8Array(cap).fill(-1), gaps: new Uint8Array(cap), stats: null as never };
  const y: Tally = { a: z(), v: z(), p: z(), n: z(), k: z(), gaps: z(), lost: z(), skip: z(), unmeas: z(), fa: z(), fp: z(), fine: new Int8Array(cap).fill(NONE) };
  slots = { w, n: z(), y };
  const all: [Float64Array | Int8Array | Uint8Array, number][] = [[w.range, -1], [w.gaps, 0], [slots.n, 0], [y.fine, NONE]];
  for (const c of [w.amps, w.volts, w.watts]) all.push([c.mn, NaN], [c.mx, NaN], [c.av!, 0]);
  for (const x of [y.a, y.v, y.p, y.n, y.k, y.gaps, y.lost, y.skip, y.unmeas, y.fa, y.fp]) all.push([x, 0]);
  return all;
});
let edgeCol: Window | null = null;
/** The same as windowCols for a view that moves by whole columns: only the rows that came since the last one are read.
 *  A column has the same value in every frame it is in. */
function movedCols(t0: number, t1: number, n: number, into: Window | undefined, stats: boolean): Window {
  const a = t0 * SPS, b = Math.floor(t1 * SPS) + 1, span = (t1 - t0) * SPS, per = span / n;
  if (!(span > 0)) return windowCols(t0, t1, n, into, stats);
  let k = levels.length - 1;
  while (k >= 0 && span / levels[k].per < 8 * n) k--;
  const how = roll.place(a, per, n, k), here = holds(k, a);
  if (how === 'moved') keptFrom = Math.max(keptFrom, roll.o);
  const L = k < 0 ? null : levels[k], end = a + span, open = L ? Math.min(Math.floor(end / L.per) * L.per, L.open()) : Math.min(end, ring.count ? ring.t[(ring.head + RING - 1) % RING] + 1 : 0);
  const fresh = how === 'new' || a > keptTo || end < keptFrom || (!holds(k, keptTo) && open > keptTo);
  // Rows of this depth are gone there: the coarser ones, as windowCols picks them.
  if (!here && (fresh || a < keptFrom - 1e-3)) { roll.forget(); return windowCols(t0, t1, n, into, stats); }
  if (fresh) { if (how !== 'new') { roll.forget(); roll.place(a, per, n, k); } keptFrom = keptTo = a; }
  const q = slots!, own: typeof colN = colN, read = (x: number, y: number) => { colN = q.n; tally = q.y; q.w.stats = noStats(); cover(k, x, y, q.w, roll.o, roll.per, roll.cap); tally = null; colN = own; };
  if (a < keptFrom - 1e-3) { read(a, keptFrom); keptFrom = a; }
  if (open > keptTo) { read(keptTo, open); keptTo = open; }
  // Out of the kept columns, then the rows of the open end.
  const w = into && into.range.length === n ? into : newWindow(n), i0 = roll.at, i1 = i0 + n;
  for (const p of ['amps', 'volts', 'watts'] as const) { w[p].mn.set(q.w[p].mn.subarray(i0, i1)); w[p].mx.set(q.w[p].mx.subarray(i0, i1)); w[p].av!.set(q.w[p].av!.subarray(i0, i1)); }
  w.range.set(q.w.range.subarray(i0, i1)); w.gaps.set(q.w.gaps.subarray(i0, i1)); w.stats = noStats();
  if (colN.length < n) colN = new Float64Array(n);
  colN.set(q.n.subarray(i0, i1)); clearSum();
  counting = stats; cover(k - (L ? 1 : 0), Math.max(a, keptTo), b, w, a, per, n); counting = true;
  const s = w.stats;
  if (stats) {
    // The first column from the finest rows, so nothing before t0 counts. The others as they were read.
    let from = 0;
    if (L) {
      const c1 = a + per, lo = Math.ceil(a / L.per) * L.per, was = colN;
      if (holds(k - 1, a) && lo < c1 && lo <= keptTo) { const edge = (edgeCol ??= newWindow(1)); edge.stats = s; colN = new Float64Array(1); cover(k - 1, a, lo, edge, a, per, 1); scan(L, lo, Math.min(c1, keptTo), edge, a, per, 1); colN = was; from = 1; }
    }
    const y = q.y;
    for (let c = from; c < n; c++) {
      const i = i0 + c;
      for (const [p, r] of [[q.w.amps, s.a], [q.w.volts, s.v], [q.w.watts, s.p]] as const) { if (p.mn[i] < r[1]) r[1] = p.mn[i]; if (p.mx[i] > r[2]) r[2] = p.mx[i]; }
      sum.gaps += y.gaps[i]; sum.k += y.k[i]; sum.lost += y.lost[i]; sum.skip += y.skip[i]; sum.unmeas += y.unmeas[i]; sum.fa.add(y.fa[i]); sum.fp.add(y.fp[i]);
      sum.a.add(y.a[i]); sum.v.add(y.v[i]); sum.p.add(y.p[i]); sum.n.add(y.n[i]); if (y.fine[i] < sum.fine) sum.fine = y.fine[i];
    }
  }
  return finish(w, n, stats);
}

function mm(c: Cols, i: number, lo: number, hi: number) {
  if (!(c.mn[i] <= lo)) c.mn[i] = lo;
  if (!(c.mx[i] >= hi)) c.mx[i] = hi;
}

/** The live rows between t0 and t1 (seconds), oldest first, for the pulse finder. Null when the live rows no longer
 *  reach back to t0. */
export function liveRows(t0: number, t1: number) {
  if (ring.count === RING && ring.t[ring.head] / SPS > t0) return null;
  // Times go up through the ring: halve, and copy whole pieces. Row by row it took 30 ms, twice a second.
  const at = (j: number) => (ring.head + RING - ring.count + j) % RING;
  const first = (ok: (s: number) => boolean) => { let lo = 0, hi = ring.count; while (lo < hi) { const m = (lo + hi) >> 1; if (ok(ring.t[at(m)] / SPS)) hi = m; else lo = m + 1; } return lo; };
  const a = first(s => s >= t0), n = Math.max(0, first(s => s > t1) - a), i = at(a), m = Math.min(n, RING - i);
  const copy = <T extends Float64Array | Float32Array | Uint32Array | Uint16Array | Int8Array>(to: T, from: ArrayLike<number> & { subarray(a: number, b: number): ArrayLike<number> }): T => { to.set(from.subarray(i, i + m)); if (n > m) to.set(from.subarray(0, n - m), m); return to; };
  const f = (x: Float64Array) => copy(new Float32Array(n), x), t = copy(new Float64Array(n), ring.t), gap = copy(new Float32Array(n), ring.gaps), cover = copy(new Uint16Array(n), ring.cov);
  for (let j = 0; j < n; j++) { t[j] /= SPS; if (gap[j] < 0) gap[j] = -gap[j]; }
  return { n, t, amax: f(ring.amax), a: f(ring.a), cnt: f(ring.n), gap, lost: copy(new Float64Array(n), ring.lostN), cov: (j: number) => cover[j], cover, fill: f(ring.fillA), vmin: f(ring.vmin), vmax: f(ring.vmax), v: f(ring.v), range: copy(new Int8Array(n), ring.range) };
}

/** What a row is for the lab (engine/lab/protocol.ts Rows). */
const rowGap = (kind: number, n: number, lost: number, gaps: number) => (lost ? 1 : gaps ? 3 : kind || !(n > 0) ? 2 : 0);

/** Means of the live history from t0 to t1 (seconds) for spans whose raw samples are gone: the finest rows that reach
 *  back to t0, `dt` seconds each. Null without data. */
export function liveMeans(t0: number, t1: number) {
  const a = t0 * SPS, b = t1 * SPS;
  let k = -1;
  while (k < levels.length - 1 && (!holds(k, a) || (b - a) / (k < 0 ? SPS / BASE_RATE : levels[k].per) > 150_000)) k++;
  const L = k < 0 ? null : levels[k], q = L ?? ring, size = L ? L.size : RING, cnt = L ? L.cnt : ring.n, base = q.head + size - q.count;
  const from = lower(q.t, q.head, q.count, size, a), n = lower(q.t, q.head, q.count, size, b) - from;
  if (!(n > 0)) return null;
  const r = { t: new Float64Array(n), i: new Float64Array(n), v: new Float64Array(n), p: new Float64Array(n), gap: new Uint8Array(n), range: new Int8Array(n), ic: new Float64Array(n), pc: new Float64Array(n) };
  for (let j = 0; j < n; j++) {
    const i = (base + from + j) % size;
    r.t[j] = q.t[i] / SPS; r.i[j] = q.a[i]; r.v[j] = q.v[i]; r.p[j] = q.p[i]; r.gap[j] = rowGap(L ? L.gaps[i] : ring.kind[i], cnt[i], q.lostN[i], L ? L.gapN[i] : ring.gaps[i]); r.range[j] = q.range[i];
    if (q.cov[i]) { r.ic[j] = (q.a[i] * cnt[i] + q.fillA[i]) / q.cov[i]; r.pc[j] = (q.p[i] * cnt[i] + q.fillP[i]) / q.cov[i]; }
  }
  return { dt: (L ? L.per : SPS / BASE_RATE) / SPS, rows: r };
}

export const setCounting = (on: boolean) => core({ k: 'count', on });

/* ---------- resets: each figure by itself, the screen at once ---------- */
const sums = () => ({ q: tot[5], e: tot[6] });
const summed = () => counted(totalsAt.peek(), sums());
const showNow = () => { shown = { ...shown, ...summed(), wattsMax: wattsTop, maxAt: topAt, maxRange: topRange }; readout.value = { ...shown, range: readout.peek().range }; };
/** Totals: one figure or all. The engine's sums go on. */
export function resetTotal1(k: TotalQ | 'all') { totalsAt.value = resetTotal(totalsAt.peek(), k, sums(), Date.now()); showNow(); }
export const resetTotals = () => resetTotal1('all');
/** The largest power. */
export function resetTop() { wattsTop = NaN; topRange = -1; topAt = Date.now(); showNow(); }
/** Statistics: one card or all, from here on. */
export function resetStats(k: StatQ | 'all') { statsFrom.value = resetStat(statsFrom.peek(), k, nowS(), Date.now()); }
/** Another unit, or the engine began again: everything from now. */
function clearCounts() { const now = Date.now(); totalsAt.value = totalsFrom(now); statsFrom.value = statsFromStart(); wattsTop = NaN; topRange = -1; topAt = now; }
