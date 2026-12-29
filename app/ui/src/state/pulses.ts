// Pulse finder maths (screen 59). Pure: no app imports, so the tests run it alone.
// Rows are blocks of raw samples with their min, max, mean and valid sample count. A pulse is a run of rows whose max is
// above the level; its charge is the sum over its valid samples and the unit's short pauses, the same as a
// selection of those rows.

export interface PulseRows {
  n: number;
  t: ArrayLike<number>; amax: ArrayLike<number>;
  /** Mean current of the row over its valid samples, and that sample count. */
  a: ArrayLike<number>; cnt: ArrayLike<number>;
  /** Samples without a value in the row, short pauses left out. */
  gap: ArrayLike<number>;
  /** Of them, lost: all of `gap` when not given. */
  lost?: ArrayLike<number>;
  /** Samples of time the row covers: its valid ones and the short pauses. `cnt` when not given. */
  cov?: (i: number) => number;
  /** What the short pauses count for charge, A times samples. None when not given. */
  fill?: ArrayLike<number>;
  /** Mean voltage and range (0 LOW, 1 MID, 2 HIGH) of the row. With both, what the unit makes by itself is no pulse. */
  v?: ArrayLike<number>; range?: ArrayLike<number>;
}
export interface Pulse { t0: number; t1: number; i0: number; i1: number; len: number; q: number; peak: number; lost: number; cut: boolean; group: number }
export interface Found {
  pulses: Pulse[];
  /** The same as numbers (`packPulses`), from the worker: `pulses` is then made when first asked for. */
  packed?: Float64Array;
  /** Over every row of the span: charge, seconds covered, lost samples. */
  q: number; t: number; lost: number;
  /** The same for the rows in no pulse. */
  restQ: number; restT: number;
}
export interface FindOpts { level: number; /** Length of one row, s. */ rowDur: number; /** Samples per second behind `cnt`. */ sps: number; /** Below-level rows up to this long stay inside a pulse, s. */ join?: number; /** What a row reaches (`topOf`). Its peak when not given. */ top?: (i: number) => number; /** One the unit made itself: left out (`ownPulse`). */ own?: (p: Pulse) => boolean; /** The pulses at the level that parts them best. */ split?: Pulse[] }

const PER_DEC = 24, FLOOR = 2e-6, LO = Math.log10(FLOOR), BINS = 8 * PER_DEC; // from 2 uA, above the noise, to 200 A
/** Noise of one sample in LOW, MID and HIGH, A, measured with nothing connected at up to 15 V, and how many times that counts as noise. */
const SIGMA = [1.3e-6, 56e-6, 3.5e-3], K = 7;
/** The part of it in each range that wanders: a mean does not take it away. LOW: 240 s at rest, 1.26 uA a sample, 1.20 a mean of 40,
 *  7.8 at most [V] 26.1266. */
const WANDER = [1.2e-6, 12e-6, 0.25e-3];
/** Noise of the mean of `n` samples in range `g`, times `K`. */
const noiseOf = (g: number, n: number) => K * Math.hypot((SIGMA[g] ?? 0) / Math.sqrt(n), WANDER[g] ?? 0);
/** The unit's own capacitor, F: while its voltage moves, this part of the capacitor's current can be left in the reading. */
const CAP = 44e-6, LEFT = 0.1;
/** Voltage is taken as moved by the unit from so many volts within `NEAR` seconds to each side. One spike there is no pulse. */
const NEAR = 0.005, MOVED = 0.2;
/** What a row reaches: its peak where that stands out of the noise, else its mean, and 0 where the mean does not either. */
export function topOf(r: PulseRows, i0: number, i1: number, rowDur: number): (i: number) => number {
  const { v, range } = r;
  if (!v || !range) return i => r.amax[i];
  const w = Math.max(1, Math.round(NEAR / rowDur));
  return i => {
    const n = r.cnt[i], s = SIGMA[range[i]];
    if (!(n > 0) || s === undefined) return r.amax[i];
    let a = Math.max(i0, i - w), b = Math.min(i1 - 1, i + w);
    while (a < i && !(v[a] === v[a] && r.cnt[a] > 0)) a++;
    while (b > i && !(v[b] === v[b] && r.cnt[b] > 0)) b--;
    const dv = b > a ? Math.abs(v[b] - v[a]) : 0, cap = b > a ? LEFT * CAP * dv / ((b - a) * rowDur) : 0;
    const x = dv < MOVED && r.amax[i] - r.a[i] >= K * s ? r.amax[i] : r.a[i];
    return x >= noiseOf(range[i], n) + cap ? x : 0;
  };
}
/** A pulse the unit made: shorter than `OWN_S` and under what its own capacitor takes at the fastest move of the voltage beside it.
 *  A device that draws as much while its voltage goes up draws it for longer. */
const OWN_S = 0.003, OVER_S = 0.001, BESIDE = 0.02, NO_V = 0.1;
/** Behind a move of the voltage the reading settles: up to 27 uA for 3 ms, 0.1 s later [V] 26.1266. */
const TAIL_S = 0.2, TAIL_LEN = 0.01, TAIL_A = 50e-6;
export function ownPulse(r: PulseRows, i0: number, i1: number, rowDur: number): ((p: { i0: number; i1: number; len: number; peak: number }) => boolean) | undefined {
  const { v } = r;
  if (!v || !r.range) return undefined;
  const w = Math.max(1, Math.round(BESIDE / rowDur)), h = Math.max(1, Math.round(OVER_S / rowDur));
  return p => {
    const tail = p.len < TAIL_LEN && p.peak < TAIL_A;
    if (p.len >= OWN_S && !tail) return false;
    if (v[p.i0] < NO_V && v[p.i1] < NO_V) return true; // nothing runs without a voltage: a relay
    let most = 0;
    for (let i = Math.max(i0, p.i0 - w); i + h <= Math.min(i1 - 1, p.i1 + w); i++) if (r.cnt[i] > 0 && r.cnt[i + h] > 0) most = Math.max(most, Math.abs(v[i + h] - v[i]));
    if (p.len < OWN_S && most >= MOVED * OVER_S / NEAR && p.peak < CAP * most / (h * rowDur)) return true;
    if (tail) for (let i = Math.max(i0, p.i0 - Math.round(TAIL_S / rowDur)); i + h <= p.i1; i++) if (r.cnt[i] > 0 && r.cnt[i + h] > 0 && Math.abs(v[i + h] - v[i]) >= MOVED * OVER_S / NEAR) return true;
    return false;
  };
}
/** What the noise reaches, A. From the quiet half of the rows with a current: the middle of them and their noise. Without their range:
 *  how far a peak stands over its row's mean there, `NOISE` times that. */
const NOISE = 2.5;
export function noiseTop(r: PulseRows, i0: number, i1: number, top: (i: number) => number = i => r.amax[i]): number {
  const step = Math.max(1, Math.floor((i1 - i0) / 4000)), rows: number[] = [];
  for (let i = i0; i < i1; i += step) if (r.cnt[i] > 0) rows.push(i);
  if (rows.length < 3) return FLOOR;
  const by = new Map(rows.map(i => [i, top(i)]));
  rows.sort((a, b) => by.get(a)! - by.get(b)!);
  const q = rows.slice(0, Math.ceil(rows.length / 2)), mid = (f: (i: number) => number) => { const v = q.map(f).sort((a, b) => a - b); return v[v.length >> 1]; };
  return Math.max(FLOOR, mid(i => r.a[i]) + (r.v && r.range ? mid(i => noiseOf(r.range![i], r.cnt[i])) : NOISE * mid(i => r.amax[i] - r.a[i])));
}
/** The level that parts the pulses from what lies between them: the middle of the widest range of levels over which the
 *  number of pulses hardly changes, many pulses before few. `prev` stays while it is still in such a range as good, so a live view
 *  does not jump. Null: nothing repeats or stands out. */
export function autoLevel(r: PulseRows, i0: number, i1: number, prev?: number, top: (i: number) => number = i => r.amax[i]): number | null {
  const up = new Float64Array(BINS + 1), bin = (v: number) => Math.max(0, Math.min(BINS - 1, Math.ceil((Math.log10(v) - LO) * PER_DEC)));
  let was = -1, high = 0, n = 0;
  for (let i = i0; i < i1; i++) {
    if (!(r.cnt[i] > 0)) continue;
    const v = top(i), b = v > FLOOR ? bin(v) : 0;
    if (was >= 0 && b > was) { up[was]++; up[b]--; }
    was = b; n++; if (b > high) high = b;
  }
  if (n < 3) return null;
  const c = new Float64Array(high); let s = 0;
  for (let k = 0; k < high; k++) { s += up[k]; c[k] = s; } // rises through the level at the top edge of bin k
  // Only levels over the noise: what goes on under it says nothing.
  const noise = noiseTop(r, i0, i1, top), low = Math.max(0, Math.floor((Math.log10(noise) - LO) * PER_DEC));
  const flat = (k: number): [number, number] => {
    let a = k, b = k + 1;
    const ok = (x: number) => x > 0 && Math.max(x, c[k]) <= Math.max(Math.min(x, c[k]) * 1.25, Math.min(x, c[k]) + 1);
    while (a > 0 && ok(c[a - 1])) a--;
    while (b < high && ok(c[b])) b++;
    return [a, b];
  };
  const score = (k: number) => { const [a, b] = flat(k); return b - a < PER_DEC / 6 ? 0 : (b - a) * Math.log2(1 + c[k]); };
  let best = -1, most = 0;
  for (let k = low; k < high; k++) if (c[k] > 0) { const x = score(k); if (x > most) { most = x; best = k; } }
  if (best < 0) return null;
  if (prev && prev > FLOOR) { const k = bin(prev) ; if (k < high && c[k] > 0 && score(k) >= most * 0.7 && prev >= noise) return prev; }
  const [a, b] = flat(best);
  if (b <= (Math.log10(noise) - LO) * PER_DEC) return null; // nothing but noise reaches the level
  return Math.max(noise, 10 ** (LO + (a + b) / 2 / PER_DEC));
}

/** How long a dip under the level may last inside a pulse: 1 ms, shorter when the pulses themselves come closer. */
export function joinFor(r: PulseRows, i0: number, i1: number, level: number, rowDur: number, most = 0.001, top: (i: number) => number = i => r.amax[i]): number {
  const gaps: number[] = []; let last = -1;
  for (let i = i0; i < i1; i++) if (r.cnt[i] > 0 && top(i) > level) { if (last >= 0 && i > last + 1) gaps.push(r.t[i] - r.t[last] - rowDur); last = i; }
  const long = gaps.reduce((n, g) => n + (g > most ? 1 : 0), 0);
  if (gaps.length < 3 || long >= Math.max(2, gaps.length * 0.02)) return most;
  gaps.sort((a, b) => a - b);
  // Few rows apart: the next pulse can come a row or two sooner, and one row is all that parts them then.
  const mid = gaps[gaps.length >> 1]; return mid < 6 * rowDur ? 0 : Math.min(most, mid / 2);
}

/** Pulses in rows [i0, i1). A pulse that touches the first or last row is `cut`: its ends are not seen. */
export function findPulses(r: PulseRows, i0: number, i1: number, o: FindOpts): Found {
  const join = o.join ?? 0.001, top = o.top ?? ((i: number) => r.amax[i]), out: Pulse[] = [], gone = r.lost ?? r.gap, cov = r.cov ?? ((i: number) => r.cnt[i]);
  let lost = 0;
  /** Charge and seconds of rows [a, b), leaving out those in `not`. */
  const charge = (a: number, b: number, not: Pulse[] = []) => {
    let s = 0, c = 0, k = 0;
    for (let i = a; i < b; i++) {
      while (k < not.length && not[k].i1 < i) k++;
      if (k < not.length && i >= not[k].i0) { i = not[k].i1; continue; }
      if (r.cnt[i] > 0) s += r.a[i] * r.cnt[i];
      if (r.fill) s += r.fill[i];
      c += cov(i);
    }
    return { q: s / o.sps, t: c / o.sps };
  };
  let first = -1, last = -1, peak = 0, reach = 0, miss = 0; // miss: seconds of lost samples since `last`
  const close = () => {
    if (first < 0) return;
    let pl = 0;
    for (let i = first; i <= last; i++) pl += Math.floor(gone[i]);
    // lost samples right before or after may be part of it
    for (let i = first - 1; i >= i0 && r.gap[i] > 0; i--) { pl += Math.floor(gone[i]); if (r.cnt[i] > 0) break; }
    for (let i = last + 1; i < i1 && r.gap[i] > 0; i++) { pl += Math.floor(gone[i]); if (r.cnt[i] > 0) break; }
    const one: Pulse = { t0: r.t[first], t1: r.t[last] + o.rowDur, i0: first, i1: last, len: r.t[last] - r.t[first] + o.rowDur, q: charge(first, last + 1).q, peak, lost: pl, cut: first === i0 || last === i1 - 1, group: -1 };
    if (!o.own?.({ ...one, peak: reach })) out.push(one);
    first = -1;
  };
  for (let i = i0; i < i1; i++) {
    const n = r.cnt[i];
    lost += Math.floor(gone[i]);
    miss += r.gap[i] / o.sps;
    // The noise decides whether one starts. Once it runs, a mean over the level goes on with it: HIGH is still on at its end.
    if (!(n > 0) || !(top(i) > o.level || (last === i - 1 && first >= 0 && r.a[i] > o.level))) continue;
    // lost samples do not end a pulse (up to 10 ms of them): the pulse is kept whole and carries their count
    if (first >= 0 && (r.t[i] - r.t[last] - o.rowDur - (miss - r.gap[i] / o.sps) > join + 1e-9 || miss > 0.01)) close();
    if (first < 0) { first = i; peak = reach = 0; }
    last = i; miss = 0;
    reach = Math.max(reach, top(i)); peak = Math.max(peak, r.amax[i]);
  }
  close();
  // The level says which pulses count, `split` what they look like: a low level glues pulses that follow each other and takes the noise beside
  // one for a part of it, and the same pulse had many lengths. What is under the best level all along keeps its own.
  if (o.split?.length) {
    const s = o.split; let k = 0;
    for (const p of out.splice(0)) { while (k < s.length && s[k].i1 < p.i0) k++; const from = k; while (k < s.length && s[k].i0 <= p.i1) out.push(s[k++]); if (k === from) out.push(p); }
  }
  const all = charge(i0, i1), rest = out.length ? charge(i0, i1, out) : all;
  return { pulses: out, q: all.q, t: all.t, lost, restQ: rest.q, restT: rest.t };
}

/** The whole search on rows [i0, i1): the level, the pulses, their types. `level` null: the signal gives it, `gave` is the one before. */
export interface Search { level: number | null; gave: number | null; rowDur: number; sps: number }
export interface Searched { gave: number | null; level: number | null; found: Found; grouped: Grouped }
export function searchPulses(r: PulseRows, i0: number, i1: number, o: Search): Searched {
  const f = topOf(r, i0, i1, o.rowDur), v = new Float64Array(Math.max(0, i1 - i0)); for (let i = i0; i < i1; i++) v[i - i0] = f(i);
  const top = (i: number) => v[i - i0], own = ownPulse(r, i0, i1, o.rowDur), at = autoLevel(r, i0, i1, o.gave ?? undefined, top);
  const find = (level: number, split?: Pulse[]) => findPulses(r, i0, i1, { level, rowDur: o.rowDur, sps: o.sps, top, own, join: level < Infinity ? joinFor(r, i0, i1, level, o.rowDur, undefined, top) : 0, split });
  const found = o.level === null ? find(at ?? Infinity) : at !== null && o.level < at ? find(o.level, find(at).pulses) : find(o.level);
  return { gave: at, level: o.level ?? at, found, grouped: groupPulses(found, o.rowDur) };
}
/** Pulses as numbers, to hand from the worker at no cost, and back. */
const W = 10;
export function packPulses(l: Pulse[]): Float64Array {
  const x = new Float64Array(l.length * W); let k = 0;
  for (const p of l) { x[k++] = p.t0; x[k++] = p.t1; x[k++] = p.i0; x[k++] = p.i1; x[k++] = p.len; x[k++] = p.q; x[k++] = p.peak; x[k++] = p.lost; x[k++] = p.cut ? 1 : 0; x[k++] = p.group; }
  return x;
}
export function unpackPulses(x: Float64Array, from = 0, to = x.length / W): Pulse[] {
  const l: Pulse[] = new Array(to - from);
  for (let i = 0, k = from * W; i < l.length; i++, k += W) l[i] = { t0: x[k], t1: x[k + 1], i0: x[k + 2], i1: x[k + 3], len: x[k + 4], q: x[k + 5], peak: x[k + 6], lost: x[k + 7], cut: x[k + 8] === 1, group: x[k + 9] };
  return l;
}

/** What a search found, its pulses still as numbers: 50,000 objects twice a second stopped the page for 0.4 s now and then to clear them. */
export function foundOf(packed: Float64Array, sums: [number, number, number, number, number]): Found {
  let l: Pulse[] | null = null; const [q, t, lost, restQ, restT] = sums;
  return { packed, get pulses() { return l ??= unpackPulses(packed); }, q, t, lost, restQ, restT };
}
const packs = new WeakMap<Found, Float64Array>();
export const packedOf = (f: Found): Float64Array => { let x = f.packed ?? packs.get(f); if (!x) packs.set(f, x = packPulses(f.pulses)); return x; };
export const countOf = (f: Found) => (f.packed ? f.packed.length / W : f.pulses.length);
/** Places in `x` of the pulses that touch t0 to t1: from, to. They are in order of time. */
export function touching(x: Float64Array, t0: number, t1: number): [number, number] {
  const first = (ok: (k: number) => boolean) => { let lo = 0, hi = x.length / W; while (lo < hi) { const m = (lo + hi) >> 1; if (ok(m * W)) hi = m; else lo = m + 1; } return lo; };
  const a = first(k => x[k + 1] >= t0); return [a, Math.max(a, first(k => x[k] > t1))];
}

export interface Group {
  index: number; count: number;
  /** Median time from one start to the next, s. NaN with one pulse. */
  every: number;
  len: number; peak: number;
  /** Mean and largest charge of one pulse, and of all. */
  qEach: number; qMax: number; qTotal: number; share: number;
  lost: number;
}
export interface Grouped { groups: Group[]; cut: { count: number; q: number; len: number; share: number }; rest: { q: number; t: number; share: number } }

const near = (a: number, b: number, k: number, abs: number) => Math.abs(a - b) <= abs || Math.max(a, b) <= Math.min(a, b) * k;

/** Pulses grouped by shape (length, charge, peak), largest total charge first. Ends are known to one row, so two charges
 *  one row apart are the same. Sets each pulse's `group`. */
export function groupPulses(f: Found, rowDur: number): Grouped {
  const sets: { rep: Pulse; list: Pulse[] }[] = [];
  const whole = f.pulses.filter(p => !p.cut);
  for (const p of [...whole].sort((a, b) => b.q - a.q)) {
    const s = sets.find(x => near(p.len, x.rep.len, 1.25, 2 * rowDur) && near(p.q, x.rep.q, 1.3, rowDur * Math.min(p.peak, x.rep.peak)) && near(p.peak, x.rep.peak, 1.6, 0));
    if (s) s.list.push(p); else sets.push({ rep: p, list: [p] });
  }
  // Neighbours whose means are this close are one type: the first pulse of a set is its largest, so a spread is cut in two.
  const mean = (l: Pulse[], k: 'q' | 'len' | 'peak') => l.reduce((n, p) => n + p[k], 0) / l.length;
  for (let i = 0; i < sets.length; i++) for (let j = i + 1; j < sets.length; j++) {
    const a = sets[i].list, b = sets[j].list;
    if (!near(mean(a, 'len'), mean(b, 'len'), 1.25, rowDur / 2) || !near(mean(a, 'q'), mean(b, 'q'), 1.25, 0) || !near(mean(a, 'peak'), mean(b, 'peak'), 1.25, 0)) continue;
    for (const p of b) a.push(p); sets.splice(j, 1); j = i; // its means moved: look at all again
  }
  const sum = (l: Pulse[], k: 'q' | 'len' | 'lost') => l.reduce((n, p) => n + p[k], 0);
  sets.sort((a, b) => sum(b.list, 'q') - sum(a.list, 'q'));
  // A part whose charge went back is under zero. Its share is of all charge moved, either way, so the shares stay
  // between 0 and 100 % and add to 100. The charges and means keep their sign.
  const cl = f.pulses.filter(p => p.cut);
  const moved = sets.reduce((n, s) => n + Math.abs(sum(s.list, 'q')), 0) + Math.abs(sum(cl, 'q')) + Math.abs(f.restQ), share = (q: number) => (moved > 0 ? Math.abs(q) / moved : NaN);
  const groups = sets.map((s, index): Group => {
    const list = s.list.sort((a, b) => a.t0 - b.t0);
    for (const p of list) p.group = index;
    const d = list.slice(1).map((p, i) => p.t0 - list[i].t0).sort((a, b) => a - b);
    // the mean of the steps near the median: row times are coarse in long files, and a missing pulse must not count
    const mid = d.length ? (d[(d.length - 1) >> 1] + d[d.length >> 1]) / 2 : NaN;
    const near1 = d.filter(x => Math.abs(x - mid) <= mid * 0.2);
    const every = near1.length ? near1.reduce((n, x) => n + x, 0) / near1.length : mid;
    const qTotal = sum(list, 'q');
    return { index, count: list.length, every, len: sum(list, 'len') / list.length, peak: list.reduce((n, p) => Math.max(n, p.peak), -Infinity),
      qEach: qTotal / list.length, qMax: list.reduce((n, p) => Math.max(n, p.q), -Infinity), qTotal, share: share(qTotal), lost: sum(list, 'lost') };
  });
  return { groups, cut: { count: cl.length, q: sum(cl, 'q'), len: sum(cl, 'len'), share: share(sum(cl, 'q')) }, rest: { q: f.restQ, t: f.restT, share: share(f.restQ) } };
}

/* ---------- names, kept by shape ---------- */
export interface Named { len: number; q: number; name: string }
const alike = (n: Named, g: { len: number; qEach: number }) => near(n.len, g.len, 1.25, 0) && near(n.q, g.qEach, 1.3, 0);
/** The name of each group: the saved name of the same shape, else "Pulse 1", "Pulse 2" by its place. */
export function groupNames(groups: Group[], saved: Named[]): string[] {
  const used = new Set<Named>();
  return groups.map((g, i) => {
    const n = saved.find(x => !used.has(x) && alike(x, g));
    if (n) used.add(n);
    return n?.name ?? `Pulse ${i + 1}`;
  });
}
export function rename(saved: Named[], g: Group, name: string): Named[] {
  const rest = saved.filter(x => !alike(x, g));
  return name.trim() ? [...rest, { len: g.len, q: g.qEach, name: name.trim().slice(0, 24) }] : rest;
}

/** Mean current of a part: its charge over its time. NaN with no time. */
export const meanOf = (q: number, t: number) => (t > 0 ? q / t : NaN);
