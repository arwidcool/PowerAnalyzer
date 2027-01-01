// Min/max level pyramid over a capture's rows (BS-PARITY gap 8, BetterSPICE decimate.ts): drawing any view of a long
// recording touches about one block per pixel column, never every row.
//
// Level 1 holds one block per 8 rows, level 2 one per 8 level-1 blocks, and so on; only whole blocks are kept, the
// unfinished tail is read from the rows. A block keeps what the plot and the stats need, exactly:
// - min and max of current, voltage and power over its rows with valid samples and no gap (the plot band),
// - the highest current range of those rows, whether any row had a gap, and the gap samples,
// - the valid-count weighted sums of current, voltage and power and the valid count (ENGINE-REPORT: block sums
//   weighted by valid count, gaps excluded and counted).
// A row range is read as the uneven rows at its two ends plus whole blocks in between, the largest that fit (at most
// 7 per level and end). Min and max are copies of row values, so a column's min/max is the same number a scan of
// every row gives. Stats min/max also count rows that hold a gap and some valid samples: those rows are listed apart.
import type { Cols } from '@/shell/plot';
import { captureKind, worse, mark, markHole, settle, HOLE } from './gapkind.ts';

/** The rows a capture keeps (one per engine block of raw samples), read by the pyramid. */
export interface Rows {
  n: number; t: Float64Array; a: Float64Array; amin: Float32Array | Float64Array; amax: Float32Array | Float64Array;
  v: Float64Array; vmin: Float32Array | Float64Array; vmax: Float32Array | Float64Array; p: Float64Array; pmin: Float64Array; pmax: Float64Array;
  /** Points without a value, each once: lost, skipped, not measured. */ lostN: Uint32Array; skipN: Uint32Array; unmeasN: Uint32Array;
  /** What the short pauses in the row count for charge and energy, A and W times samples. */ fillA: Float64Array; fillP: Float64Array;
  cnt: Float64Array; gapN: Float64Array; /** 1 a gap, 2 no value but nothing lost, 3 only the current has no value: vmin and vmax hold. gapkind.ts tells why. */ gaps: Uint8Array; range: Int8Array;
}

/** Samples of time a row covers: the valid ones and the unit's pauses of 100 µs at most, which are in no gap count. */
export const covered = (r: Pick<Rows, 'cnt' | 'gapN' | 'lostN' | 'skipN' | 'unmeasN'>, i: number) => r.cnt[i] + Math.max(0, r.lostN[i] + r.skipN[i] + r.unmeasN[i] - Math.trunc(r.gapN[i]));

/** Most lost samples a row of a recording holds in `lostN`, 3 h of them. A longer hole fills it, and its gap count has them all. */
export const LOST_MAX = 2 ** 32 - 1;
export const lostAt = (r: Pick<Rows, 'lostN' | 'gapN'>, i: number) => (r.lostN[i] < LOST_MAX ? r.lostN[i] : Math.max(LOST_MAX, Math.trunc(r.gapN[i])));

export type Stat3 = [number, number, number];
/** As SpanStats in selmath.ts. */
export interface ColStats { a: Stat3; v: Stat3; p: Stat3; dur: number; n: number; gaps: number; lost: number; skipped: number; unmeasured: number; q: number; e: number; /** Finest range a current in it was measured in, -1 none. */ fine: number }
export interface ColsOut { amps: Cols; volts: Cols; watts: Cols; range: Int8Array; gaps: Uint8Array; stats: ColStats }

/** Compensated (Neumaier) sum: a window of 400 000 rows adds up without drift. */
export class KSum {
  s = 0; c = 0;
  add(x: number) { const t = this.s + x; this.c += Math.abs(this.s) >= Math.abs(x) ? (this.s - t) + x : (x - t) + this.s; this.s = t; }
  get() { return this.s + this.c; }
}

const B = 8, SH = 3, NONE = 9;

class Level {
  n = 0;
  amn = new Float64Array(64); amx = new Float64Array(64); vmn = new Float64Array(64); vmx = new Float64Array(64);
  pmn = new Float64Array(64); pmx = new Float64Array(64);
  sa = new Float64Array(64); sv = new Float64Array(64); sp = new Float64Array(64); wn = new Float64Array(64); gn = new Float64Array(64);
  /** Samples lost, skipped, not measured. */ ln = new Float64Array(64); kn = new Float64Array(64); un = new Float64Array(64);
  /** Charge and energy of the short pauses. */ fa = new Float64Array(64); fp = new Float64Array(64);
  gf = new Uint8Array(64); /** Kind of the rows without a value or a gap count. */ qf = new Uint8Array(64); rg = new Int8Array(64); /** Finest range, NONE without a current. */ fl = new Int8Array(64);
  grow() {
    if (this.n < this.amn.length) return;
    const g = <T extends Float64Array | Float32Array | Uint8Array | Int8Array>(x: T): T => { const y = new (x.constructor as any)(x.length * 2); y.set(x); return y; };
    this.amn = g(this.amn); this.amx = g(this.amx); this.vmn = g(this.vmn); this.vmx = g(this.vmx); this.pmn = g(this.pmn); this.pmx = g(this.pmx);
    this.sa = g(this.sa); this.sv = g(this.sv); this.sp = g(this.sp); this.wn = g(this.wn); this.gn = g(this.gn); this.ln = g(this.ln); this.kn = g(this.kn); this.un = g(this.un); this.fa = g(this.fa); this.fp = g(this.fp); this.gf = g(this.gf); this.qf = g(this.qf); this.rg = g(this.rg); this.fl = g(this.fl);
  }
  bytes() { return this.amn.length * (8 * 16 + 4); }
}

/** What a read of a row range gathers. */
class Acc {
  amn = Infinity; amx = -Infinity; vmn = Infinity; vmx = -Infinity; pmn = Infinity; pmx = -Infinity;
  /** Plain sums for a column's mean. */
  ca = 0; cv = 0; cp = 0; cn = 0;
  rg = -1; fl = NONE; gf = 0; qf = 0; gn = 0; wn = 0; ln = 0; kn = 0; un = 0; sums = false; fa = new KSum(); fp = new KSum(); sa = new KSum(); sv = new KSum(); sp = new KSum();
  reset(sums: boolean) {
    this.amn = this.vmn = this.pmn = Infinity; this.amx = this.vmx = this.pmx = -Infinity;
    this.ca = this.cv = this.cp = this.cn = 0;
    this.rg = -1; this.fl = NONE; this.gf = 0; this.qf = 0; this.gn = 0; this.wn = 0; this.ln = 0; this.kn = 0; this.un = 0; this.sums = sums;
    if (sums) { this.fa = new KSum(); this.fp = new KSum(); this.sa = new KSum(); this.sv = new KSum(); this.sp = new KSum(); }
  }
  row(r: Rows, i: number) {
    const kind = r.gaps[i] ? captureKind(r, i) : 0;
    this.ln += lostAt(r, i); this.kn += r.skipN[i]; this.un += r.unmeasN[i];
    if (this.sums) { this.fa.add(r.fillA[i]); this.fp.add(r.fillP[i]); }
    this.gn += Math.trunc(r.gapN[i]); if (r.gaps[i] === 2) this.qf = worse(this.qf, kind); else if (kind) this.gf = worse(this.gf, kind);
    if (r.gaps[i] === 3) {
      if (r.vmin[i] < this.vmn) this.vmn = r.vmin[i]; if (r.vmax[i] > this.vmx) this.vmx = r.vmax[i];
    }
    const nn = r.cnt[i];
    if (!(nn > 0)) return; // a row with no valid sample adds nothing
    if (r.range[i] >= 0 && r.range[i] < this.fl) this.fl = r.range[i];
    if (!r.gaps[i]) {
      const amn = r.amin[i], amx = r.amax[i], vmn = r.vmin[i], vmx = r.vmax[i], pmn = r.pmin[i], pmx = r.pmax[i];
      if (amn < this.amn) this.amn = amn; if (amx > this.amx) this.amx = amx;
      if (vmn < this.vmn) this.vmn = vmn; if (vmx > this.vmx) this.vmx = vmx;
      if (pmn < this.pmn) this.pmn = pmn; if (pmx > this.pmx) this.pmx = pmx;
      if (r.range[i] > this.rg) this.rg = r.range[i];
    }
    this.ca += r.a[i] * nn; this.cv += r.v[i] * nn; this.cp += r.p[i] * nn; this.cn += nn;
    if (this.sums) { this.sa.add(r.a[i] * nn); this.sv.add(r.v[i] * nn); this.sp.add(r.p[i] * nn); this.wn += nn; }
  }
  block(l: Level, j: number) {
    this.ln += l.ln[j]; this.kn += l.kn[j]; this.un += l.un[j];
    if (this.sums) { this.fa.add(l.fa[j]); this.fp.add(l.fp[j]); }
    this.gn += l.gn[j]; this.gf = worse(this.gf, l.gf[j]); this.qf = worse(this.qf, l.qf[j]);
    if (l.amn[j] < this.amn) this.amn = l.amn[j]; if (l.amx[j] > this.amx) this.amx = l.amx[j];
    if (l.vmn[j] < this.vmn) this.vmn = l.vmn[j]; if (l.vmx[j] > this.vmx) this.vmx = l.vmx[j];
    if (l.pmn[j] < this.pmn) this.pmn = l.pmn[j]; if (l.pmx[j] > this.pmx) this.pmx = l.pmx[j];
    if (l.rg[j] > this.rg) this.rg = l.rg[j]; if (l.fl[j] < this.fl) this.fl = l.fl[j];
    this.ca += l.sa[j]; this.cv += l.sv[j]; this.cp += l.sp[j]; this.cn += l.wn[j];
    if (this.sums && l.wn[j] > 0) { this.sa.add(l.sa[j]); this.sv.add(l.sv[j]); this.sp.add(l.sp[j]); this.wn += l.wn[j]; }
  }
  store(l: Level) {
    l.grow(); const j = l.n++;
    l.amn[j] = this.amn; l.amx[j] = this.amx; l.vmn[j] = this.vmn; l.vmx[j] = this.vmx; l.pmn[j] = this.pmn; l.pmx[j] = this.pmx;
    l.rg[j] = this.rg; l.fl[j] = this.fl; l.gf[j] = this.gf; l.qf[j] = this.qf; l.gn[j] = this.gn;
    l.ln[j] = this.ln; l.kn[j] = this.kn; l.un[j] = this.un; l.fa[j] = this.fa.get(); l.fp[j] = this.fp.get();
    l.sa[j] = this.sa.get(); l.sv[j] = this.sv.get(); l.sp[j] = this.sp.get(); l.wn[j] = this.wn;
  }
}

export class Pyramid {
  levels: Level[] = [];
  /** Rows that hold a gap and valid samples: their min/max count in the stats but not in the plot band. */
  private gapRows = new Int32Array(64); private nGap = 0;
  /** Rows whose current range differs from the row with a value before them. */
  private turns = new Int32Array(64); private nTurn = 0; private lastRange = -1;
  private done = 0; private acc = new Acc();
  private sps: number;
  constructor(sps: number) { this.sps = sps; }

  /** Takes the rows added since the last call. */
  update(r: Rows) {
    const acc = this.acc;
    for (let i = this.done; i < r.n; i++) {
      if (i > 1 && r.t[i] - r.t[i - 1] >= Math.max(HOLE / this.sps, 1.9 * (r.t[1] - r.t[0]))) this.jumps.push(i - 1);
      if (r.gaps[i] && r.cnt[i] > 0) {
        if (this.nGap === this.gapRows.length) { const g = new Int32Array(this.nGap * 2); g.set(this.gapRows); this.gapRows = g; }
        this.gapRows[this.nGap++] = i;
      }
      if (!r.gaps[i]) {
        if (this.lastRange >= 0 && r.range[i] !== this.lastRange) {
          if (this.nTurn === this.turns.length) { const g = new Int32Array(this.nTurn * 2); g.set(this.turns); this.turns = g; }
          this.turns[this.nTurn++] = i;
        }
        this.lastRange = r.range[i];
      }
      if ((i + 1) & (B - 1)) continue;
      // a whole block of rows: level 1, then each level above while its last block completes one
      acc.reset(true);
      for (let k = i + 1 - B; k <= i; k++) acc.row(r, k);
      if (!this.levels.length) this.levels.push(new Level());
      acc.store(this.levels[0]);
      for (let lv = 0; (this.levels[lv].n & (B - 1)) === 0; lv++) {
        const l = this.levels[lv];
        acc.reset(true);
        for (let j = l.n - B; j < l.n; j++) acc.block(l, j);
        if (lv + 1 === this.levels.length) this.levels.push(new Level());
        acc.store(this.levels[lv + 1]);
      }
    }
    this.done = r.n;
  }

  /** Gathers rows [i0, i1) into `acc`: uneven ends row by row or block by block, whole blocks in between. */
  private read(r: Rows, i0: number, i1: number, sums: boolean) {
    const acc = this.acc; acc.reset(sums);
    let lo = i0, hi = i1;
    while (lo < hi && (lo & (B - 1))) acc.row(r, lo++);
    while (hi > lo && (hi & (B - 1))) acc.row(r, --hi);
    lo >>= SH; hi >>= SH;
    for (let lv = 0; lv < this.levels.length && lo < hi; lv++) {
      const l = this.levels[lv];
      if (lv + 1 === this.levels.length || hi - lo < 2 * B) { for (let j = lo; j < hi; j++) acc.block(l, j); return; }
      while (lo < hi && (lo & (B - 1))) acc.block(l, lo++);
      while (hi > lo && (hi & (B - 1))) acc.block(l, --hi);
      lo >>= SH; hi >>= SH;
    }
  }

  /** Bins the rows from t0 to t1 into n columns: min/max per column, gaps marked, stats over the span. The same result
   *  as colsScan, reading about one block per column. */
  cols(r: Rows, t0: number, t1: number, n: number): ColsOut {
    this.update(r);
    const w = emptyCols(n);
    const span = t1 - t0, s = w.stats, acc = this.acc;
    const first = lowerBound(r.t, r.n, t0, 0), end = upperBound(r.t, r.n, t1, first);
    const col = (i: number) => Math.min(n - 1, Math.floor((r.t[i] - t0) / span * n));
    const N = new Float64Array(n), sums = [w.amps.av!, w.volts.av!, w.watts.av!]; for (const x of sums) x.fill(0);
    let b = first;
    while (b < end) {
      const c = col(b);
      // last row of column c: rows are in time order, so the column number only grows
      let lo = b + 1, hi = end;
      while (lo < hi) { const m = (lo + hi) >>> 1; if (col(m) > c) hi = m; else lo = m + 1; }
      this.read(r, b, lo, false);
      w.gaps[c] = acc.gf || (acc.vmn <= acc.vmx ? 0 : acc.qf);
      if (acc.vmn <= acc.vmx) { w.volts.mn[c] = acc.vmn; w.volts.mx[c] = acc.vmx; }
      if (acc.amn <= acc.amx) { w.amps.mn[c] = acc.amn; w.amps.mx[c] = acc.amx; w.watts.mn[c] = acc.pmn; w.watts.mx[c] = acc.pmx; w.range[c] = acc.rg; }
      N[c] += acc.cn; sums[0][c] += acc.ca; sums[1][c] += acc.cv; sums[2][c] += acc.cp;
      // The last row over the edge of the column: its part beyond it counts in the next one.
      const i = lo - 1, k = r.cnt[i], next = c + 1 < n && lo < end && k > 0 ? Math.min(1, Math.max(0, 1 - ((c + 1) * span / n - (r.t[i] - t0)) / (r.t[lo] - r.t[i]))) * k : 0;
      if (next > 0 && r.t[lo] - r.t[i] < 2 * span / n) { N[c] -= next; N[c + 1] += next; sums[0][c] -= r.a[i] * next; sums[0][c + 1] += r.a[i] * next; sums[1][c] -= r.v[i] * next; sums[1][c + 1] += r.v[i] * next; sums[2][c] -= r.p[i] * next; sums[2][c + 1] += r.p[i] * next; }
      b = lo;
    }
    for (const x of sums) for (let c = 0; c < n; c++) x[c] /= N[c];
    this.holes(r, w.gaps, t0, first, end, span / n);
    this.read(r, first, end, true);
    s.a[1] = acc.amn; s.a[2] = acc.amx; s.v[1] = acc.vmn; s.v[2] = acc.vmx; s.p[1] = acc.pmn; s.p[2] = acc.pmx;
    // rows with a gap and valid samples count in the stats min/max
    for (let k = lowerBoundI(this.gapRows, this.nGap, first); k < this.nGap && this.gapRows[k] < end; k++) {
      const i = this.gapRows[k];
      s.a[1] = Math.min(s.a[1], r.amin[i]); s.a[2] = Math.max(s.a[2], r.amax[i]);
      s.v[1] = Math.min(s.v[1], r.vmin[i]); s.v[2] = Math.max(s.v[2], r.vmax[i]);
      s.p[1] = Math.min(s.p[1], r.pmin[i]); s.p[2] = Math.max(s.p[2], r.pmax[i]);
    }
    if (acc.wn > 0) { s.a[0] = acc.sa.get() / acc.wn; s.v[0] = acc.sv.get() / acc.wn; s.p[0] = acc.sp.get() / acc.wn; s.dur = (acc.wn + acc.ln + acc.kn + acc.un - acc.gn) / this.sps; s.n = acc.wn; }
    s.q = (acc.sa.get() + acc.fa.get()) / this.sps; s.e = (acc.sp.get() + acc.fp.get()) / this.sps;
    s.gaps = acc.gn; s.lost = acc.ln; s.skipped = acc.kn; s.unmeasured = acc.un; s.fine = acc.fl === NONE ? -1 : acc.fl;
    return w;
  }

  /** Row before each hole without rows. */
  private jumps: number[] = [];
  private holes(r: Rows, g: Uint8Array, t0: number, first: number, end: number, per: number) {
    for (const i of this.jumps) if (i + 1 >= first && i < end) markHole(g, r.t[i] - t0, r.t[i + 1] - t0, per);
  }

  /** Range changes between the rows with a value from t0 to t1. */
  rangeChanges(r: Rows, t0: number, t1: number): number {
    this.update(r);
    let i = lowerBound(r.t, r.n, t0, 0); const end = upperBound(r.t, r.n, t1, i);
    while (i < end && r.gaps[i]) i++;
    return Math.max(0, lowerBoundI(this.turns, this.nTurn, end) - lowerBoundI(this.turns, this.nTurn, i + 1));
  }

  /** Bytes the pyramid holds (arrays as allocated). */
  bytes() { return this.levels.reduce((s, l) => s + l.bytes(), 0) + this.gapRows.byteLength + this.turns.byteLength; }
}

function emptyCols(n: number): ColsOut {
  const mk = (): Cols => ({ mn: new Float64Array(n).fill(NaN), mx: new Float64Array(n).fill(NaN), av: new Float64Array(n).fill(NaN) });
  return { amps: mk(), volts: mk(), watts: mk(), range: new Int8Array(n).fill(-1), gaps: new Uint8Array(n),
    stats: { a: [NaN, Infinity, -Infinity], v: [NaN, Infinity, -Infinity], p: [NaN, Infinity, -Infinity], dur: 0, n: 0, gaps: 0, lost: 0, skipped: 0, unmeasured: 0, q: 0, e: 0, fine: -1 } };
}
/** First index with t[i] >= x. */
function lowerBound(t: Float64Array, n: number, x: number, lo: number) { let hi = n; while (lo < hi) { const m = (lo + hi) >>> 1; if (t[m] < x) lo = m + 1; else hi = m; } return lo; }
/** First index with t[i] > x. */
function upperBound(t: Float64Array, n: number, x: number, lo: number) { let hi = n; while (lo < hi) { const m = (lo + hi) >>> 1; if (t[m] <= x) lo = m + 1; else hi = m; } return lo; }
function lowerBoundI(a: Int32Array, n: number, x: number) { let lo = 0, hi = n; while (lo < hi) { const m = (lo + hi) >>> 1; if (a[m] < x) lo = m + 1; else hi = m; } return lo; }

/** Every row read one by one (the binning before the pyramid): the reference the pyramid is checked against. */
export function colsScan(r: Rows, t0: number, t1: number, n: number, sps: number): ColsOut {
  const w = emptyCols(n);
  const sa = new KSum(), sv = new KSum(), sp = new KSum(), fa = new KSum(), fp = new KSum(); let wn = 0, gp = 0, cv = 0;
  const span = t1 - t0, s = w.stats;
  const mm = (c: Cols, i: number, lo: number, hi: number) => { if (!(c.mn[i] <= lo)) c.mn[i] = lo; if (!(c.mx[i] >= hi)) c.mx[i] = hi; };
  for (let i = lowerBound(r.t, r.n, t0, 0); i < r.n && r.t[i] <= t1; i++) {
    const c = Math.min(n - 1, Math.floor((r.t[i] - t0) / span * n));
    if (r.gaps[i]) { mark(w.gaps, c, captureKind(r, i), r.gaps[i] === 2); gp += Math.trunc(r.gapN[i]); }
    if (r.gaps[i] === 3) {
      mm(w.volts, c, r.vmin[i], r.vmax[i]); s.v[1] = Math.min(s.v[1], r.vmin[i]); s.v[2] = Math.max(s.v[2], r.vmax[i]);
    }
    cv += covered(r, i); s.lost += lostAt(r, i); s.skipped += r.skipN[i]; s.unmeasured += r.unmeasN[i]; fa.add(r.fillA[i]); fp.add(r.fillP[i]);
    const nn = r.cnt[i];
    if (!(nn > 0)) continue;
    if (r.range[i] >= 0 && (s.fine < 0 || r.range[i] < s.fine)) s.fine = r.range[i];
    const amn = r.amin[i], amx = r.amax[i], vmn = r.vmin[i], vmx = r.vmax[i], pmn = r.pmin[i], pmx = r.pmax[i];
    if (!r.gaps[i]) { mm(w.amps, c, amn, amx); mm(w.volts, c, vmn, vmx); mm(w.watts, c, pmn, pmx); if (r.range[i] > w.range[c]) w.range[c] = r.range[i]; }
    sa.add(r.a[i] * nn); sv.add(r.v[i] * nn); sp.add(r.p[i] * nn); wn += nn;
    s.a[1] = Math.min(s.a[1], amn); s.a[2] = Math.max(s.a[2], amx);
    s.v[1] = Math.min(s.v[1], vmn); s.v[2] = Math.max(s.v[2], vmx);
    s.p[1] = Math.min(s.p[1], pmn); s.p[2] = Math.max(s.p[2], pmx);
  }
  if (wn > 0) { s.a[0] = sa.get() / wn; s.v[0] = sv.get() / wn; s.p[0] = sp.get() / wn; s.dur = cv / sps; s.n = wn; }
  for (let i = Math.max(2, lowerBound(r.t, r.n, t0, 0)); i < r.n && r.t[i - 1] <= t1; i++) if (r.t[i] - r.t[i - 1] >= Math.max(HOLE / sps, 1.9 * (r.t[1] - r.t[0]))) markHole(w.gaps, r.t[i - 1] - t0, r.t[i] - t0, span / n);
  settle(w.gaps, c => w.volts.mn[c] !== w.volts.mn[c]);
  s.gaps = gp; s.q = (sa.get() + fa.get()) / sps; s.e = (sp.get() + fp.get()) / sps;
  return w;
}

/** Random views of `r` read through `cols` and by colsScan: the number of views where a column's min, max, gap or
 *  range differs, or the stats differ (min/max exactly, means to 1e-12). Run by the tests and the timing checks. */
export function checkViews(r: Rows, cols: (t0: number, t1: number, n: number) => ColsOut, views: number, sps: number, seed = 1): { views: number; bad: number; first: string } {
  let x = seed >>> 0 || 1; const rnd = () => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x / 4294967296; };
  let bad = 0, first = '';
  const T0 = r.t[0], T1 = r.t[r.n - 1];
  const same = (a: number, b: number) => a === b || (a !== a && b !== b);
  const near = (a: number, b: number) => same(a, b) || Math.abs(a - b) <= 1e-12 * Math.max(Math.abs(a), Math.abs(b));
  for (let k = 0; k < views; k++) {
    const span = (T1 - T0) * Math.pow(10, -6 * rnd()), a = T0 + (T1 - T0 - span) * rnd(), n = 1 + Math.floor(rnd() * 2000);
    const p = cols(a, a + span, n), q = colsScan(r, a, a + span, n, sps);
    let why = '';
    for (let c = 0; c < n && !why; c++) {
      for (const [nm, u, v] of [['I', p.amps, q.amps], ['V', p.volts, q.volts], ['P', p.watts, q.watts]] as const)
        if (!same(u.mn[c], v.mn[c]) || !same(u.mx[c], v.mx[c])) { why = `${nm} column ${c}`; break; }
      if (!why && (p.gaps[c] !== q.gaps[c] || p.range[c] !== q.range[c])) why = `gap/range column ${c}`;
      if (!why && p.stats.fine !== q.stats.fine) why = `finest range ${p.stats.fine} vs ${q.stats.fine}`;
    }
    const ps = p.stats, qs = q.stats;
    if (!why) for (const key of ['a', 'v', 'p'] as const) {
      if (!same(ps[key][1], qs[key][1]) || !same(ps[key][2], qs[key][2])) why = `stats ${key} min/max`;
      else if (!near(ps[key][0], qs[key][0])) why = `stats ${key} mean ${ps[key][0]} vs ${qs[key][0]}`;
    }
    if (!why && !(near(ps.q, qs.q) && near(ps.e, qs.e))) why = 'stats charge or energy';
    if (!why && (ps.n !== qs.n || ps.gaps !== qs.gaps || ps.dur !== qs.dur || ps.lost !== qs.lost || ps.skipped !== qs.skipped || ps.unmeasured !== qs.unmeasured)) why = 'stats counts';
    if (why) { bad++; if (!first) first = `view ${a}..${a + span} n ${n}: ${why}`; }
  }
  return { views, bad, first };
}
