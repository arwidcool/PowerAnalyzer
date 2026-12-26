// The live data path, the same in every build: raw PAS1 bytes -> live core (worker, pa-wasm) -> live rows ring -> plot.
// Data is used when it lands (owner 12-16): bytes go into the engine the moment the link hands them over, rows into
// the ring the moment the core has them; the screen draws once per frame. Raw samples first: the engine sees every sample; the ring only holds
// the reduced live view.
import { Since, type SinceQ } from './since';
import { silence } from '@/link/silence';
import { nextFrame } from './popout';
import { signal, computed, effect } from '@preact/signals';
import { Avg, ROW } from '@/engine/types';
import { send as core, sinks, coreBins, coreSpan } from '@/engine/live/client';
import { ZoomStore, type Ask } from './zoomstore';
import { RAW_HOLD } from '@/engine/live/protocol';
import { TAKEN } from '@/link/device';
import { drawn, type Drawn } from './drawn';
import type { Batch } from '@/engine/live/protocol';
import { openLink, type Link } from '@/link';
import { desktopRecChunk } from '@/link/desktop';
import { recordBytes, rawTap, rec, stopRecording } from './record';
import { showToast } from './ui';
import { trigRow, trigSrc, trigEdges, trigTimed, trigTick } from './trigger';
import type { Cols } from '@/shell/plot';
import { liveClock } from './clock';

import { READ_MAX, READ_DEF, clampRead, meanOfLast, voltsOfLast } from './readavg';
import { KSum } from './pyramid';
import { lay } from './lay';
import { LATE_S, paceFor } from './pace.ts';
import { addOwn, liveOwn } from './ownspan.ts';
import { HOLE, markHole, isQuiet, kindOf, mark, rowKind, settle, worse } from './gapkind.ts';
import { ViewPts } from './viewpts';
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
  lostN: Uint32Array; skipN: Uint32Array; unmeasN: Uint32Array; private none = [0, 0, 0];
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
    this.lostN = new Uint32Array(size); this.skipN = new Uint32Array(size); this.unmeasN = new Uint32Array(size); this.fillA = new Float64Array(size); this.fillP = new Float64Array(size);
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
export const WIN_MIN = 0.001, WIN_MAX = 36 * 3600;

const ring = {
  t: new Float64Array(RING), a: new Float64Array(RING), amin: new Float64Array(RING), amax: new Float64Array(RING),
  v: new Float64Array(RING), vmin: new Float64Array(RING), vmax: new Float64Array(RING),
  p: new Float64Array(RING), pmin: new Float64Array(RING), pmax: new Float64Array(RING), n: new Float64Array(RING),
  /** Points without a value. Negative: only the current has none. */
  gaps: new Int32Array(RING), /** Why, see state/gapkind.ts. */ kind: new Uint8Array(RING), range: new Int8Array(RING), head: 0, count: 0,
  /** Of each row, samples without a value by kind, short pauses too. `cov`: samples of time it covers. */
  lostN: new Uint32Array(RING), skipN: new Uint16Array(RING), unmeasN: new Uint16Array(RING), cov: new Uint16Array(RING),
  /** What the short pauses count for charge and energy. */ fillA: new Float64Array(RING), fillP: new Float64Array(RING),
};

export interface Readout { volts: number; amps: number; watts: number; range: number; coulombs: number; joules: number; gapPoints: number; ampsMean: number;
  /** Mean power over every raw sample since the totals started: the mean of v*i, never mean V times mean I. */
  wattsMean: number;
  /** Largest power of any raw sample since the totals started. */
  wattsMax: number; /** Finest range of the figures, and the range of the largest power. */ fine: number; maxRange: number }
export interface Counters { frames: number; lost: number; drop: number; blank: number; resync: number; seqGap: number; bad: number; valid: number }

export const link = signal<Link | null>(null);
export const linkError = signal<string | null>(null);
export const readout = signal<Readout>({ volts: NaN, amps: NaN, watts: NaN, range: -1, coulombs: 0, joules: 0, gapPoints: 0, ampsMean: NaN, wattsMean: NaN, wattsMax: NaN, fine: -1, maxRange: -1 });
export const counters = signal<Counters>({ frames: 0, lost: 0, drop: 0, blank: 0, resync: 0, seqGap: 0, bad: 0, valid: 0 });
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
/** The big figures: mean over this many seconds, shown 10 times a second (state/readavg.ts has the steps). */
export const readAvg = signal(clampRead(kept('pa.readAvg', v => v > 0 && v <= READ_MAX, READ_DEF)));
export function setReadAvg(s: number) { readAvg.value = clampRead(s); keep('pa.readAvg', readAvg.value); }
export const frameTick = signal(0);
/** Stream bytes per second and screen frames per second, over the last second. */
export const rates = signal({ bytes: 0, fps: 0 });
/** When the totals started (ms since epoch). */
export const totalsSince = signal(Date.now());

let stopStream: (() => void) | null = null;

/** The points the plot draws when they are not the history's own min and max. Means at 10 kSPS and below are the means
 *  the history already holds, so a new rate shows at once over the whole plot. Other points come from a second engine
 *  in the core, from a few seconds back on. */
/** The means of the live rows (-1) and of the levels 0 to 2, kept all the time: a picked rate shows its own means as
 *  far back as the history goes, never coarser ones. */
const means = [-1, 0, 1, 2].map(k => (k < 0 ? new ViewPts(RING, SPS / BASE_RATE) : new ViewPts(levels[k].size, levels[k].per)));
/** Points of the core. The set drawn before stays on screen until the first points of the new one are there. */
let pts = new ViewPts(), before = new ViewPts(), waits = false, ptsRate = 0;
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
  if (view && src === null) { if (!waits) { [pts, before] = [before, pts]; beforeRate = ptsRate; } pts.reset(); waits = true; ptsRate = r; }
  else { waits = false; before.reset(); pts.reset(); }
  core({ k: 'view', v: id, rate: view && src === null ? r : 0, avg, keep: now.keep && now.keep + LATE });
}
/** New points at the chosen rate from the core. */
function points(m: Batch) {
  if (!view || view.src !== null || !m.vt || !m.vy || m.v !== view.id) return;
  if (m.vcut) pts.reset(); // the history stands before a cut
  if (m.vn) { waits = false; before.reset(); }
  const y = m.vy;
  for (let k = 0, o = 0; k < m.vn; k++, o += 7) {
    if (!y[o + 6]) pts.add(m.vt[k], y[o], y[o + 1], y[o + 2], y[o + 3], y[o + 4], y[o + 5]);
    else if (y[o + 6] === 3) pts.add(m.vt[k], NaN, NaN, y[o + 2], y[o + 3], NaN, NaN); // only the voltage
  }
}
/** The columns the live plot draws: the chosen points, before the first of them the history. The statistics always
 *  come from the history, which holds every sample. The result is used again two calls later. */
const spare: (Window | undefined)[] = [undefined, undefined]; let turn = 0;
export function plotCols(t0: number, t1: number, n: number, still = false, stats = true): Window {
  const w = windowCols(t0, t1, n, spare[turn ^= 1], stats), d = drawn(t1 - t0, n, liveRate.peek(), liveAvg.peek());
  // A view that stands still is read by itself (zoomIn): the points that follow the stream stay as they are for it.
  const own = still && d.raw;
  if (!own && (d.rate !== now.rate || d.avg !== now.avg || d.keep > now.keep)) { now = d; openView(); }
  spare[turn] = w;
  const src = view?.src ?? null, p = !view ? null : src !== null ? (own ? null : means[src + 1]) : waits ? before : pts;
  const a = t0 * SPS, rate = src !== null ? now.rate : waits ? beforeRate : ptsRate, step = p ? p.step(a, SPS / rate) : Infinity;
  // Points that follow the stream are gone sooner than the history: then that is finer.
  if (p && (src !== null || !still || step < histStep(a))) p.draw(t0, t1, n, w.amps, w.volts, w.watts, waits, now.raw ? 0 : SPS / rate, w.gaps);
  zoomIn(t0, t1, n, w, still, d, src !== null ? step : Math.min(step, histStep(a)));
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
function histStep(a: number): number {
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
  const e = events.peek();
  // Range changes come many times a second: they make room first, so the rare events stay.
  const old = e.length >= 400 ? Math.max(0, e.findIndex(x => x.kind === 'range')) : -1;
  events.value = [...(old < 0 ? e : e.filter((_, k) => k !== old)), { t, at: Date.now(), text, warn, kind }];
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
let tot: Float64Array = new Float64Array(16), cnt: Float64Array = new Float64Array(10), linkId = -1;
let bytesIn = 0, frames = 0, rateT = performance.now();

let drawing = false;
/** Open the link for this build (or `target`: 'demo' or a host name) and start the live view. A link already open
 *  is closed first. The same unit goes on after its history with a gap, another one starts a new one. */
let gen = 0;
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
      first = -Infinity; base = NaN; viewT = 0; bestNow = bestLast = -Infinity; liveClock.reset();
      liveOwn.length = 0; ring.count = 0; ring.head = 0; since.clear(Date.now()); for (const L of levels) L.reset(); for (const p of means) p.reset(); rawFrom = 0; rawKept = null;
      tot.fill(0); cnt.fill(0); prevRange = -1; events.value = []; lossLine = null; lossLog = new LossLog(); (globalThis as { __paLoss?: unknown }).__paLoss = lossLog.all; /* read by the page tests */ totalsSince.value = Date.now();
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
    tot = m.tot; if (tot[9] < counted) wattsTop = NaN; counted = tot[9]; cnt = m.cnt; uncorrected.value = m.unc;
    rawFrom = m.rawFrom; rawKept = m.rawKept; losses(m); land(m.rows, m.n); points(m); if (m.own) addOwn(liveOwn, m.own); if (m.edges) trigEdges(m.edges); if (m.timed) trigTimed(m.timed); void trigTick();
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
export const sinceRev = signal(0);
export function resetSince(k: SinceQ, what: 'avg' | 'mm') { since.reset(k, what, Date.now()); sinceRev.value++; }
/** New rows into the history. */
const was = [0, 0, 0];
function land(rows: Float64Array, n: number) {
  for (let k = 0; k < n; k++) {
    const o = k * ROW, h = ring.head;
    ring.t[h] = rows[o]; ring.a[h] = rows[o + 1]; ring.amin[h] = rows[o + 2]; ring.amax[h] = rows[o + 3];
    ring.v[h] = rows[o + 4]; ring.vmin[h] = rows[o + 5]; ring.vmax[h] = rows[o + 6];
    const kind = rowKind(rows[o + 7], rows[o + 12], rows[o + 8]);
    ring.gaps[h] = rows[o + 7]; ring.kind[h] = kind; ring.range[h] = rows[o + 8];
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
    trigRow(rows[o] / SPS, rows[o + 2], rows[o + 3], rows[o + 5], rows[o + 6], g > 0 || (g < 0 && trigSrc() !== 'V'));
    if (!kind && rows[o + 8] !== prevRange) {
      if (prevRange >= 0 && rows[o + 8] >= 0) addEvent(`Range ${RN[prevRange]} to ${RN[rows[o + 8]]}`, false, rows[o] / SPS, 'range');
      prevRange = rows[o + 8];
    }
  }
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
    if (performance.now() - readAt >= 100) counters.value = { frames: cnt[0], bad: cnt[3], lost: cnt[4], resync: cnt[5], seqGap: cnt[6], valid: cnt[7], drop: cnt[8], blank: cnt[9] };
    // Every figure on screen, totals too: 10 times a second.
    if (performance.now() - readAt >= 100) { readAt = performance.now(); shown = figures(); readout.value = { ...shown, coulombs: tot[5], joules: tot[6], gapPoints: tot[7], ampsMean: tot[0], wattsMean: tot[9] > 0 ? tot[8] : NaN, wattsMax: wattsTop, maxRange: topRange }; }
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
let readAt = 0, counted = 0, wattsTop = NaN, topRange = -1, shown = { volts: NaN, amps: NaN, watts: NaN, range: -1, fine: -1 };
/** Finest range among the rows with a current in the `span` samples up to row `last`. */
function finest(last: number, span: number) {
  let f = NONE;
  for (let k = 0, i = last; k < ring.count && ring.t[last] - ring.t[i] <= span; k++, i = (i + RING - 1) % RING) if (ring.n[i] > 0 && ring.range[i] >= 0 && ring.range[i] < f) { f = ring.range[i]; if (!f) break; }
  return f === NONE ? -1 : f;
}
function figures(): typeof shown {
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
  amps: Cols; volts: Cols; watts: Cols; range: Int8Array; gaps: Uint8Array;
  /** `dur`: seconds covered by valid samples and the unit's short pauses, so charge and energy never use time that
   *  holds no data. */
  /** Each [mean, min, max] over the raw samples behind the rows: means are sum(row mean * valid count) / sum(valid
   *  count), p is the mean of v*i per sample. `n` valid samples, `gaps` gap points (excluded, counted).
   *  `lost`, `skipped`, `unmeasured`: every sample without a value once, the short pauses too. */
  stats: { a: [number, number, number]; v: [number, number, number]; p: [number, number, number]; dur: number; n: number; gaps: number; lost: number; skipped: number; unmeasured: number; q: number; e: number; /** Finest range a current in it was measured in, -1 none. */ fine: number };
}

const newCols = (n: number): Cols => ({ mn: new Float64Array(n).fill(NaN), mx: new Float64Array(n).fill(NaN) });

/** First of the `count` rows, oldest first, whose time is `x` samples or later. */
function lower(t: Float64Array, head: number, count: number, size: number, x: number) {
  let a = 0, b = count;
  while (a < b) { const m = (a + b) >> 1; if (t[(head + size - count + m) % size] < x) a = m + 1; else b = m; }
  return a;
}
const sum = { fa: new KSum(), fp: new KSum(), a: new KSum(), v: new KSum(), p: new KSum(), n: new KSum(), k: 0, gaps: 0, lost: 0, skip: 0, unmeas: 0, fine: NONE };

/** The exact sums are formed only when they are shown: with every frame they took a quarter of a core. */
/** Add the rows of the live ring (`L` null) or a level with a time from `a` up to `b` samples. */
let counting = true;
function scan(L: Level | null, a: number, b: number, w: Window, s0: number, perCol: number, n: number) {
  const q = L ?? ring, size = L ? L.size : RING, st = w.stats, cnt = L ? L.cnt : ring.n, gapN = L ? L.gapN : ring.gaps;
  const from = lower(q.t, q.head, q.count, size, a), base = q.head + size - q.count;
  const hole = Math.max(HOLE, 1.9 * (L?.per ?? 0)); let was = from > 0 ? q.t[(base + from - 1) % size] : NaN;
  for (let j = from; j < q.count; j++) {
    const i = (base + j) % size, t = q.t[i];
    if (t - was >= hole) markHole(w.gaps, was - s0, t - s0, perCol);
    was = t;
    if (t >= b) break;
    const c = Math.max(0, Math.min(n - 1, Math.floor((t - s0) / perCol)));
    const kind = L ? L.gaps[i] : ring.kind[i];
    if (kind) { mark(w.gaps, c, kind, !gapN[i]); if (counting) sum.gaps += Math.abs(gapN[i]); }
    if (L ? !L.ok[i] && L.vm[i] === L.vm[i] : onlyV(q.gaps[i], cnt[i], q.v[i], q.vmin[i], q.vmax[i])) { // the voltage goes on
      if (q.range[i] > w.range[c]) w.range[c] = q.range[i];
      mm(w.volts, c, q.vmin[i], q.vmax[i]);
      if (q.vmin[i] < st.v[1]) st.v[1] = q.vmin[i]; if (q.vmax[i] > st.v[2]) st.v[2] = q.vmax[i];
    }
    if (counting) { sum.k += q.cov[i]; sum.lost += q.lostN[i]; sum.skip += q.skipN[i]; sum.unmeas += q.unmeasN[i]; sum.fa.add(q.fillA[i]); sum.fp.add(q.fillP[i]); }
    const nn = cnt[i];
    if (!(nn > 0)) continue; // a row with no valid sample adds nothing
    const amn = q.amin[i], amx = q.amax[i], vmn = q.vmin[i], vmx = q.vmax[i], pmn = q.pmin[i], pmx = q.pmax[i];
    // Drawn with a gap in it too: its valid samples are real.
    mm(w.amps, c, amn, amx); mm(w.volts, c, vmn, vmx); mm(w.watts, c, pmn, pmx); if (q.range[i] > w.range[c]) w.range[c] = q.range[i];
    if (!counting) continue;
    const fl = L ? L.fine[i] : ring.range[i]; if (fl >= 0 && fl < sum.fine) sum.fine = fl;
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
export function windowCols(t0: number, t1: number, n: number, into?: Window, stats = true): Window {
  let w = into;
  if (w && w.range.length === n) {
    for (const c of [w.amps, w.volts, w.watts]) { c.mn.fill(NaN); c.mx.fill(NaN); }
    w.range.fill(-1); w.gaps.fill(0);
  } else w = { amps: newCols(n), volts: newCols(n), watts: newCols(n), range: new Int8Array(n).fill(-1), gaps: new Uint8Array(n), stats: null as never };
  const s = w.stats = { a: [NaN, Infinity, -Infinity], v: [NaN, Infinity, -Infinity], p: [NaN, Infinity, -Infinity], dur: 0, n: 0, gaps: 0, lost: 0, skipped: 0, unmeasured: 0, q: 0, e: 0, fine: -1 };
  const a = t0 * SPS, b = Math.floor(t1 * SPS) + 1, span = (t1 - t0) * SPS;
  if (!(span > 0)) return w;
  // The coarsest level that still has 8 rows per column, then coarser while it no longer reaches back to t0.
  let k = levels.length - 1;
  while (k >= 0 && span / levels[k].per < 8 * n) k--;
  while (k < levels.length - 1 && !holds(k, a)) k++;
  sum.fa = new KSum(); sum.fp = new KSum(); sum.a = new KSum(); sum.v = new KSum(); sum.p = new KSum(); sum.n = new KSum(); sum.k = sum.gaps = sum.lost = sum.skip = sum.unmeas = 0; sum.fine = NONE;
  counting = stats; cover(k, a, b, w, a, span / n, n); counting = true;
  settle(w.gaps, c => w.volts.mn[c] !== w.volts.mn[c]);
  if (!stats) return w;
  const wn = sum.n.get();
  if (wn > 0) { s.a[0] = sum.a.get() / wn; s.v[0] = sum.v.get() / wn; s.p[0] = sum.p.get() / wn; s.dur = sum.k / SPS; s.n = wn; }
  s.q = (sum.a.get() + sum.fa.get()) / SPS; s.e = (sum.p.get() + sum.fp.get()) / SPS;
  s.gaps = sum.gaps; s.lost = sum.lost; s.skipped = sum.skip; s.unmeasured = sum.unmeas; s.fine = sum.fine === NONE ? -1 : sum.fine;
  return w;
}

function mm(c: Cols, i: number, lo: number, hi: number) {
  if (!(c.mn[i] <= lo)) c.mn[i] = lo;
  if (!(c.mx[i] >= hi)) c.mx[i] = hi;
}

/** The live rows between t0 and t1 (seconds), oldest first, for the pulse finder. Null when the live rows no longer
 *  reach back to t0. */
export function liveRows(t0: number, t1: number) {
  if (ring.count === RING && ring.t[ring.head] / SPS > t0) return null;
  let a = 0, b = 0;
  while (b < ring.count && ring.t[(ring.head + RING - 1 - b) % RING] / SPS > t1) b++;
  a = b;
  while (a < ring.count && ring.t[(ring.head + RING - 1 - a) % RING] / SPS >= t0) a++;
  const n = a - b;
  const cov = new Float64Array(n), r = { n, t: new Float64Array(n), amax: new Float64Array(n), a: new Float64Array(n), cnt: new Float64Array(n), gap: new Float64Array(n), lost: new Float64Array(n), cov: (j: number) => cov[j], fill: new Float64Array(n), vmin: new Float64Array(n), vmax: new Float64Array(n) };
  for (let j = 0; j < n; j++) {
    const i = (ring.head + RING - a + j) % RING;
    r.t[j] = ring.t[i] / SPS; r.amax[j] = ring.amax[i]; r.a[j] = ring.a[i]; r.cnt[j] = ring.n[i]; r.gap[j] = Math.abs(ring.gaps[i]); r.lost[j] = ring.lostN[i]; cov[j] = ring.cov[i]; r.fill[j] = ring.fillA[i]; r.vmin[j] = ring.vmin[i]; r.vmax[j] = ring.vmax[i];
  }
  return r;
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
export function resetTotals() { core({ k: 'reset' }); totalsSince.value = Date.now(); }
