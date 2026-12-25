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
}
export interface Pulse { t0: number; t1: number; i0: number; i1: number; len: number; q: number; peak: number; lost: number; cut: boolean; group: number }
export interface Found {
  pulses: Pulse[];
  /** Over every row of the span: charge, seconds covered, lost samples. */
  q: number; t: number; lost: number;
  /** The same for the rows in no pulse. */
  restQ: number; restT: number;
}
export interface FindOpts { level: number; /** Length of one row, s. */ rowDur: number; /** Samples per second behind `cnt`. */ sps: number; /** Below-level rows up to this long stay inside a pulse, s. */ join?: number }

/** Pulses in rows [i0, i1). A pulse that touches the first or last row is `cut`: its ends are not seen. */
export function findPulses(r: PulseRows, i0: number, i1: number, o: FindOpts): Found {
  const join = o.join ?? 0.001, out: Pulse[] = [], gone = r.lost ?? r.gap, cov = r.cov ?? ((i: number) => r.cnt[i]);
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
  let first = -1, last = -1, peak = 0, miss = 0; // miss: seconds of lost samples since `last`
  const close = () => {
    if (first < 0) return;
    let pl = 0;
    for (let i = first; i <= last; i++) pl += Math.floor(gone[i]);
    // lost samples right before or after may be part of it
    for (let i = first - 1; i >= i0 && r.gap[i] > 0; i--) { pl += Math.floor(gone[i]); if (r.cnt[i] > 0) break; }
    for (let i = last + 1; i < i1 && r.gap[i] > 0; i++) { pl += Math.floor(gone[i]); if (r.cnt[i] > 0) break; }
    out.push({ t0: r.t[first], t1: r.t[last] + o.rowDur, i0: first, i1: last, len: r.t[last] - r.t[first] + o.rowDur, q: charge(first, last + 1).q, peak, lost: pl, cut: first === i0 || last === i1 - 1, group: -1 });
    first = -1;
  };
  for (let i = i0; i < i1; i++) {
    const n = r.cnt[i];
    lost += Math.floor(gone[i]);
    miss += r.gap[i] / o.sps;
    if (!(n > 0) || !(r.amax[i] > o.level)) continue;
    // lost samples do not end a pulse (up to 10 ms of them): the pulse is kept whole and carries their count
    if (first >= 0 && (r.t[i] - r.t[last] - o.rowDur - (miss - r.gap[i] / o.sps) > join + 1e-9 || miss > 0.01)) close();
    if (first < 0) { first = i; peak = 0; }
    last = i; miss = 0;
    if (r.amax[i] > peak) peak = r.amax[i];
  }
  close();
  const all = charge(i0, i1), rest = out.length ? charge(i0, i1, out) : all;
  return { pulses: out, q: all.q, t: all.t, lost, restQ: rest.q, restT: rest.t };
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
export interface Grouped { groups: Group[]; cut: { count: number; q: number; len: number }; rest: { q: number; t: number; share: number } }

const near = (a: number, b: number, k: number, abs: number) => Math.abs(a - b) <= abs || Math.max(a, b) <= Math.min(a, b) * k;

/** Pulses grouped by shape (length, charge, peak), largest total charge first. Sets each pulse's `group`. */
export function groupPulses(f: Found, rowDur: number): Grouped {
  const sets: { rep: Pulse; list: Pulse[] }[] = [];
  const whole = f.pulses.filter(p => !p.cut);
  for (const p of [...whole].sort((a, b) => b.q - a.q)) {
    const s = sets.find(x => near(p.len, x.rep.len, 1.25, 2 * rowDur) && near(p.q, x.rep.q, 1.3, 0) && near(p.peak, x.rep.peak, 1.6, 0));
    if (s) s.list.push(p); else sets.push({ rep: p, list: [p] });
  }
  const sum = (l: Pulse[], k: 'q' | 'len' | 'lost') => l.reduce((n, p) => n + p[k], 0);
  sets.sort((a, b) => sum(b.list, 'q') - sum(a.list, 'q'));
  const parts = sum(f.pulses, 'q') + f.restQ, share = (q: number) => (parts > 0 ? q / parts : NaN);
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
  const cl = f.pulses.filter(p => p.cut);
  return { groups, cut: { count: cl.length, q: sum(cl, 'q'), len: sum(cl, 'len') }, rest: { q: f.restQ, t: f.restT, share: share(f.restQ) } };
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
