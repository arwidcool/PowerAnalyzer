// A voltage over time, from a CSV or a recording, as the fewest-error sequence of at most 256 steps and ramps. Pure and
// slow on long data: run by seqfit.worker.ts. tests/seqfit.test.mjs.
import { MAX_STEPS, stepSeconds, type Step } from './seqmath.ts';
import { STEP_MIN, V_STEP } from './seqcheck.ts';

/** Points in time order. `lo` and `hi`: the lowest and highest voltage there. `brk`: the voltage jumps there, or nothing is
 *  known since the point before: that one is held. */
export interface Volts { t: Float64Array; lo: Float64Array; hi: Float64Array; brk: Uint8Array;
  /** Jumps placed by the samples, and seconds without a voltage. */
  edges: number; lost: number }
export interface Fit { steps: Step[]; /** Largest distance of the steps from the data, volts, and its time. */ err: number; at: number; seconds: number; edges: number; lost: number }

/** An error under this is not worth a step: of a recording, whose noise would take them all, and of a file, half the unit's
 *  setting step. */
export const FLOOR = 0.001, FLOOR_FILE = V_STEP / 2;
const RAMP_MAX = 3600, HOLD_MAX = 36_000;

/* ---------- a file ---------- */
const NUM = /^[-+]?(\d+([.,]\d*)?|[.,]\d+)(e[-+]?\d+)?$/i;
const scaleOf = (h: string, of: 'time' | 'volt') => {
  const u = /(?:^|[\s_([/])(ns|us|µs|μs|ms|s|sec|seconds|min|h|mv|uv|µv|v)\)?\]?\s*$/i.exec(h.trim())?.[1].toLowerCase();
  const T: Record<string, number> = { ns: 1e-9, us: 1e-6, 'µs': 1e-6, 'μs': 1e-6, ms: 1e-3, min: 60, h: 3600 }, V: Record<string, number> = { mv: 1e-3, uv: 1e-6, 'µv': 1e-6 };
  return (u && (of === 'time' ? T : V)[u]) || 1;
};
/** Time and voltage columns of a CSV: by their names, else the first two. The text of the problem when it cannot be used. */
export function readVolts(text: string, maxV: number): { t: number[]; v: number[] } | string {
  const lines = text.replace(/^\uFEFF/, '').split(/\r?\n/), t: number[] = [], v: number[] = [];
  let none: [number, number] | null = null; // first line without a voltage, and its time
  let sep = '', tc = 0, vc = 1, ts = 1, vs = 1, head = false;
  for (let n = 0; n < lines.length; n++) {
    const l = lines[n].trim();
    if (!l || l[0] === '#') continue;
    if (!sep) sep = l.includes(';') ? ';' : l.includes('\t') ? '\t' : ',';
    const c = l.split(sep).map(x => x.trim().replace(/^"|"$/g, ''));
    if (!t.length && !head && !(NUM.test(c[0] ?? '') && NUM.test(c[1] ?? ''))) {
      head = true;
      const ti = c.findIndex(x => /^(time|t)(?![a-z])/i.test(x)), vi = c.findIndex(x => /volt|^v(\b|_)/i.test(x));
      if (c.length < 2) return 'No time and voltage columns.';
      if (ti >= 0 && vi < 0) return 'No voltage column.';
      if (ti >= 0) { tc = ti; vc = vi; }
      ts = scaleOf(c[tc], 'time'); vs = scaleOf(c[vc], 'volt');
      continue;
    }
    // Its own export has no voltage where none was measured or the output was off: a slot or two between, a longer time
    // before and after.
    if (NUM.test(c[tc] ?? '') && c[vc] === '') { none ??= [n + 1, +c[tc].replace(',', '.') * ts]; continue; }
    if (!NUM.test(c[tc] ?? '') || !NUM.test(c[vc] ?? '')) return `Line ${n + 1} is not a time and a voltage.`;
    const x = +(+c[tc].replace(',', '.') * ts).toPrecision(14), y = +(+c[vc].replace(',', '.') * vs).toPrecision(14);
    if (none && t.length && x - none[1] > 101e-6) return `Line ${none[0]} has no voltage.`;
    none = null;
    if (t.length && x < t[t.length - 1]) return `Line ${n + 1}: the time goes back.`;
    if (y < 0 || y > maxV) return `Line ${n + 1}: ${+y.toPrecision(5)} V. The unit makes 0 to ${maxV} V.`;
    t.push(x); v.push(y);
  }
  if (t.length < 2) return 'Two points or more are needed.';
  if (!(t[t.length - 1] > t[0])) return 'All times are the same.';
  return { t, v };
}
/** Straight lines between the points, or each voltage held to the next time. The last one is held for the shortest step. */
export function pointVolts(p: { t: number[]; v: number[] }, held: boolean): Volts {
  const n = p.t.length, m = held ? 2 * n : n, o = { t: new Float64Array(m), lo: new Float64Array(m), hi: new Float64Array(m), brk: new Uint8Array(m), edges: 0, lost: 0 };
  for (let k = 0; k < n; k++) {
    const at = p.t[k] - p.t[0];
    if (!held) { o.t[k] = at; o.lo[k] = o.hi[k] = p.v[k]; if (k && p.t[k] === p.t[k - 1]) o.brk[k] = 1; continue; }
    o.t[2 * k] = at; o.t[2 * k + 1] = k + 1 < n ? p.t[k + 1] - p.t[0] : at + STEP_MIN;
    o.lo[2 * k] = o.hi[2 * k] = o.lo[2 * k + 1] = o.hi[2 * k + 1] = p.v[k];
    if (k) o.brk[2 * k] = 1;
  }
  return o;
}

/* ---------- a recording ---------- */
/** A jump: the voltage moves this far inside one column and stays there. */
const EDGE = 0.05;
/** Lowest and highest voltage of equal columns, NaN without samples. `cross(c, v)`: the time in column c where the samples
 *  pass v, from t0. */
export function columnVolts(mn: Float64Array, mx: Float64Array, seconds: number, cross: (c: number, v: number) => number): Volts {
  const n = mn.length, dt = seconds / n, t: number[] = [], lo: number[] = [], hi: number[] = [], brk: number[] = [];
  const mid = (c: number) => (mn[c] + mx[c]) / 2, wide = (c: number) => mx[c] - mn[c] > EDGE;
  let edges = 0, lost = 0, b = 0;
  const put = (at: number, c: number, k: number) => { t.push(at); lo.push(mn[c]); hi.push(mx[c]); brk.push(k); };
  for (let c = 0; c < n; c++) {
    if (!(mn[c] <= mx[c])) { lost += dt; b = 1; continue; }
    const was = c > 0 && mn[c - 1] <= mx[c - 1] && !wide(c - 1), next = c + 1 < n && mn[c + 1] <= mx[c + 1] && !wide(c + 1);
    if (wide(c) && was && next && Math.abs(mid(c + 1) - mid(c - 1)) > EDGE) {
      // The step before runs to the jump, the next one starts there.
      const at = cross(c, (mid(c - 1) + mid(c + 1)) / 2);
      put(at, c - 1, 0); put(at, c + 1, 1); put((c + 1) * dt, c + 1, 0);
      edges++; b = 0; continue;
    }
    if (c > 0 && was && !wide(c) && !b && Math.max(mn[c] - mx[c - 1], mn[c - 1] - mx[c]) > EDGE) { edges++; b = 1; }
    put(c * dt, c, b); put((c + 1) * dt, c, 0); b = 0;
  }
  return { t: Float64Array.from(t), lo: Float64Array.from(lo), hi: Float64Array.from(hi), brk: Uint8Array.from(brk), edges, lost };
}

/* ---------- the fit ---------- */
/** One step from `a` on, over the points i to j. */
interface Seg { a: number; j: number; ramp: boolean; y: number; end: number }
/** The longest step or ramp from each point on, every point within `eps`. Null when more than `max` are needed. A step
 *  may pass a jump or a gap that stays within `eps`, a ramp not a gap. */
function cover(d: Volts, eps: number, max: number): Seg[] | null {
  const { t, lo, hi, brk } = d, n = t.length, out: Seg[] = [];
  // No ramp ends outside the voltages of the data: the unit may not go there.
  let i = 0, at = 0, y = NaN, top = 0, bot = Infinity;
  for (let k = 0; k < n; k++) { if (hi[k] > top) top = hi[k]; if (lo[k] < bot) bot = lo[k]; }
  while (i < n) {
    if (out.length === max) return null;
    // a held voltage
    let a = -Infinity, b = Infinity, j = i, forced = false;
    // Started between two points: the line between them counts from there.
    const mid = i > 0 && !brk[i] && at > t[i - 1] && at < t[i], f = mid ? (at - t[i - 1]) / (t[i] - t[i - 1]) : 0;
    if (mid) { a = hi[i - 1] + f * (hi[i] - hi[i - 1]); b = lo[i - 1] + f * (lo[i] - lo[i - 1]); }
    const l0 = mid ? b : lo[i], h0 = mid ? a : hi[i];
    for (let k = i; k < n && t[k] - at <= HOLD_MAX; k++) {
      const a2 = Math.max(a, hi[k]), b2 = Math.min(b, lo[k]);
      if (k > i && a2 - b2 > 2 * eps && t[k - 1] - at >= SHORT) break;
      a = a2; b = b2; j = k; forced = (k > i || mid) && a - b > 2 * eps;
      if (forced) break;
    }
    let g: Seg = { a: at, j, ramp: false, y: (a + b) / 2, end: t[j] };
    // a ramp from the voltage before
    let s0 = -Infinity, s1 = Infinity, ramp = false;
    if (y === y) for (let k = i; k < n && !(k > i && brk[k] && t[k] > t[k - 1]) && t[k] - at <= RAMP_MAX; k++) {
      const dt = t[k] - at;
      if (dt <= 0) { if (hi[k] - eps > y + 1e-12 || lo[k] + eps < y - 1e-12) break; continue; }
      const p = Math.max(s0, (hi[k] - eps - y) / dt), q = Math.min(s1, (lo[k] + eps - y) / dt);
      if (p > q + 1e-12) break;
      s0 = p; s1 = q;
      if (dt >= SHORT && (forced || t[k] > g.end)) { g = { a: at, j: k, ramp: true, y: Math.min(top, Math.max(bot, y + (p + q) / 2 * dt)), end: t[k] }; ramp = true; forced = false; }
    }
    if (forced && !ramp) {
      // The voltage moves on at once: the shortest step, at the voltage it has when the step ends, then it is followed.
      const end = at + STEP_MIN;
      let k = i; while (k < n && t[k] < end) k++;
      y = (h0 + l0) / 2;
      if (k > i) y = (hi[k - 1] + lo[k - 1]) / 2;
      if (k > 0 && k < n && !brk[k]) { const w = (end - t[k - 1]) / (t[k] - t[k - 1]); y = (hi[k - 1] + lo[k - 1] + w * (hi[k] + lo[k] - hi[k - 1] - lo[k - 1])) / 2; }
      out.push({ a: at, j: k - 1, ramp: false, y, end }); i = k; at = end;
      continue;
    }
    y = g.y; out.push(g);
    const k = g.j + 1;
    if (k >= n) break;
    if (brk[k] || t[k] === t[g.j] || t[g.j] <= at) { i = k; at = t[k]; } else { i = g.j; at = t[g.j]; }
  }
  return out;
}
/** STEP_MIN less the rounding of file times. */
const SHORT = STEP_MIN - 1e-9;
const us = (x: number) => Math.round(x * 1e6) / 1e6;
function build(d: Volts, segs: Seg[], limit: number): Fit {
  const end = d.t[d.t.length - 1], steps: Step[] = [];
  segs.forEach((g, k) => {
    const from = us(g.a), to = us(k + 1 < segs.length ? segs[k + 1].a : Math.max(end, g.end)), ramp = g.ramp ? us(us(g.end) - from) : 0;
    if (to - from < STEP_MIN / 2 && k) return;   // the last point alone: no time left
    steps.push({ shape: g.ramp ? 'Ramp' : 'Step', v: +Math.max(0, g.y).toFixed(5), i: limit, ramp, hold: us(to - from - ramp), rec: false, stopA: null });
  });
  return { steps, ...worst(d, steps), seconds: end, edges: d.edges, lost: d.lost };
}
/** The largest distance between the steps and the data: at every point and at every start of a step, both sides. */
function worst(d: Volts, steps: Step[]): { err: number; at: number } {
  const { t, lo, hi, brk } = d, n = t.length;
  let err = 0, at = 0, k = 0, s = 0, a = 0, was = 0;
  const off = (y: number, l: number, h: number) => Math.max(Math.abs(h - y), Math.abs(l - y));
  const say = (e: number, x: number) => { if (e > err) { err = e; at = x; } };
  // voltage of step s at time x of the run
  const y = (x: number) => { const p = steps[s]; return p.shape === 'Ramp' && x < a + p.ramp ? was + (p.v - was) * (x - a) / p.ramp : p.v; };
  while (k < n) {
    const b = a + stepSeconds(steps[s]), last = s === steps.length - 1;
    if (t[k] < b - 1e-6 || last) { say(off(y(t[k]), lo[k], hi[k]), t[k]); k++; continue; }
    // the end of step s: points on it, or the line between the points around it
    const left = steps[s].v, next = steps[s + 1], right = next.shape === 'Ramp' ? left : next.v;
    let on = false;
    while (k < n && Math.abs(t[k] - b) <= 1e-6) {
      const jump = (k > 0 && t[k - 1] === t[k]) || (k + 1 < n && t[k + 1] === t[k]) || brk[k] || (k + 1 < n && brk[k + 1]);
      const l = off(left, lo[k], hi[k]), r = off(right, lo[k], hi[k]);
      say(jump ? Math.min(l, r) : Math.max(l, r), t[k]); on = true; k++;
    }
    if (!on && k > 0 && k < n && !brk[k]) { const f = (b - t[k - 1]) / (t[k] - t[k - 1]), L = lo[k - 1] + f * (lo[k] - lo[k - 1]), H = hi[k - 1] + f * (hi[k] - hi[k - 1]); say(Math.max(off(left, L, H), off(right, L, H)), b); }
    was = left; a = b; s++;
  }
  return { err, at };
}
/** The steps with the smallest largest error, at most `max` of them. An error under `floor` is not worth a step. */
export function fitVolts(d: Volts, limit: number, max = MAX_STEPS, floor = FLOOR): Fit {
  if (d.t.length < 2) throw new Error('No voltage in the data.');
  const first = cover(d, 0, max) ?? cover(d, floor, max);
  if (first) return build(d, first, limit);
  let top = 0, bot = Infinity;
  for (let k = 0; k < d.t.length; k++) { top = Math.max(top, d.hi[k]); bot = Math.min(bot, d.lo[k]); }
  let bad = floor, good = (top - bot) / 2 + 1e-9, best = cover(d, good, max);
  if (!best) throw new Error(`Over ${max} parts of ${HOLD_MAX / 3600} h.`);
  for (let k = 0; k < 40 && good / bad > 1.002; k++) { const e = Math.sqrt(bad * good), c = cover(d, e, max); if (c) { good = e; best = c; } else bad = e; }
  return build(d, best, limit);
}

/** The voltage of steps at a time, as the unit makes it. Before the first: 0 V. */
export function voltAt(steps: Step[], x: number): number {
  let t = 0, prev = 0;
  for (const s of steps) {
    const e = t + stepSeconds(s);
    if (x < e) return s.shape === 'Ramp' && x < t + s.ramp ? prev + (s.v - prev) * (x - t) / s.ramp : s.v;
    t = e; prev = s.v;
  }
  return prev;
}
/** What the preview draws of long data: lowest and highest of equal columns. */
export function drawVolts(d: Volts, cols = 800): { mn: Float64Array; mx: Float64Array } {
  const mn = new Float64Array(cols).fill(NaN), mx = new Float64Array(cols).fill(NaN), end = d.t[d.t.length - 1] || 1;
  const put = (c: number, lo: number, hi: number) => { if (!(mn[c] <= lo)) mn[c] = lo; if (!(mx[c] >= hi)) mx[c] = hi; };
  for (let k = 0; k < d.t.length; k++) {
    const c = Math.min(cols - 1, Math.floor(d.t[k] / end * cols));
    put(c, d.lo[k], d.hi[k]);
    if (!k || d.brk[k]) continue;
    const a = Math.min(cols - 1, Math.floor(d.t[k - 1] / end * cols));
    for (let q = a + 1; q < c; q++) { const f = (q / cols * end - d.t[k - 1]) / (d.t[k] - d.t[k - 1]); put(q, d.lo[k - 1] + f * (d.lo[k] - d.lo[k - 1]), d.hi[k - 1] + f * (d.hi[k] - d.hi[k - 1])); }
  }
  return { mn, mx };
}
