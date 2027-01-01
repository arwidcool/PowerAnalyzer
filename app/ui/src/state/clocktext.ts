// Clock time for the plot: the link from stream time to this PC's clock, and ticks and labels as time of day.
// Pure, tests/clock.test.mjs.
import type { CapHeader } from './capture';

const STEP = 10, DRIFT = 300e-6;
/** Stream time (seconds) to PC time (ms since 1970). Samples arrive late by a changing amount, so the quickest arrival of
 *  every 10 s is kept as a point, and times between two points lie on the line between them: a unit whose clock
 *  runs a little fast or slow stays right for hours. What stays is the link's least delay, some ms. */
export class ClockLink {
  /** Stream time, page time and what the PC clock adds to the page time (ms), per point. The last one may still improve. */
  private t: number[] = []; private p: number[] = []; private d: number[] = [];
  private from = 0;
  reset() { this.t = []; this.p = []; this.d = []; }
  /** The newest sample `t` was here at page time `perf`, when the PC clock said `wall`. */
  add(t: number, perf: number, wall: number) {
    const k = this.t.length - 1, d = wall - perf;
    if (k < 0) { this.t.push(t); this.p.push(perf); this.d.push(d); this.from = t; return; }
    if (t <= this.t[k]) return;
    // No crystal is off by more than DRIFT: anything later than that is delay, not time.
    const j = t - this.from < STEP ? k - 1 : k;
    const latest = j < 0 ? Infinity : this.p[j] + (t - this.t[j]) * 1000 * (1 + DRIFT), at = Math.min(perf, latest);
    if (t - this.from >= STEP) { this.t.push(t); this.p.push(at); this.d.push(d); this.from = t; return; }
    if (at - t * 1000 <= this.p[k] - this.t[k] * 1000) { this.t[k] = t; this.p[k] = at; this.d[k] = d; }
  }
  /** PC time of stream time `t`, NaN before the first sample. */
  at(t: number): number {
    const n = this.t.length; if (!n) return NaN;
    let a = 0, b = n; while (a < b) { const m = (a + b) >> 1; if (this.t[m] <= t) a = m + 1; else b = m; }
    if (a === 0 || a === n) { const k = a ? n - 1 : 0; return this.p[k] + this.d[k] + (t - this.t[k]) * 1000; }
    const f = (t - this.t[a - 1]) / (this.t[a] - this.t[a - 1]);
    const w0 = this.p[a - 1] + this.d[a - 1], w1 = this.p[a] + this.d[a];
    return w0 + (w1 - w0) * f;
  }
}

const ms = (iso: string | undefined) => { const v = iso ? Date.parse(iso) : NaN; return isFinite(v) ? v : NaN; };
/** PC time of a recording's first sample, NaN when its file does not say. Files from before `firstAt`: a plain recording
 *  started at `started`; a trigger capture or a kept part has the time it was made there, which is not its start. */
export function firstWall(h: CapHeader | null, name: string): number {
  if (!h) return NaN;
  if (h.firstAt) return ms(h.firstAt);
  if (h.from) return /^capture-[\d-]+$/.test(h.from.name) ? ms(h.started) + h.from.t0 * 1000 : NaN;
  return /^(trig|kept)-/.test(name) ? NaN : ms(h.started);
}
/** The start to show: the first sample's time when known. */
export const startedOf = (h: CapHeader | null) => h?.firstAt ?? h?.started;

const p2 = (n: number) => String(n).padStart(2, '0');
/** PC time `dt` seconds after `wall` as whole seconds and the rest. Kept apart: ms since 1970 in one number holds no tenth of a µs. */
function parts(wall: number, dt: number): [Date, number] {
  const s0 = Math.floor(wall / 1000), r = (wall - s0 * 1000) / 1000 + dt, s = Math.floor(r + 1e-9);
  return [new Date((s0 + s) * 1000), Math.max(0, r - s)];
}
/** Time of day `dt` seconds after a PC time, `digits` behind the seconds, cut, never rounded into the next second.
 *  -1: without seconds. */
export function clockText(wall: number, digits = 3, dt = 0): string {
  if (!isFinite(wall)) return '-';
  const [d, f] = parts(wall, dt), k = 10 ** Math.max(0, digits), frac = Math.min(k - 1, Math.floor(f * k + 1e-3));
  return `${p2(d.getHours())}:${p2(d.getMinutes())}${digits < 0 ? '' : `:${p2(d.getSeconds())}`}${digits > 0 ? `.${String(frac).padStart(digits, '0')}` : ''}`;
}
/** Date and time of day, as a table takes it. */
export function clockFull(wall: number, digits = 6, dt = 0): string {
  if (!isFinite(wall)) return '';
  const [d] = parts(wall, dt);
  return `${d.getFullYear()}-${p2(d.getMonth() + 1)}-${p2(d.getDate())} ${clockText(wall, digits, dt)}`;
}
/** Date and time of day to the second, the same in every list and file: 2027-02-01 17:20:19. `-` for none. */
export const when = (at: string | number | undefined) => clockFull(at === undefined ? NaN : +new Date(at), 0) || '-';
/** Digits behind the seconds that tell two times `dt` seconds apart: at least the ms, at most a tenth of a µs. */
export const clockDigits = (dt: number) => Math.min(7, Math.max(3, dt > 0 ? Math.ceil(-Math.log10(dt) - 1e-9) : 3));

const STEPS = [1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 10800, 21600, 43200, 86400];
/** Round times of day between t0 and t1 (plot seconds), about `n` of them. `wall0`: PC time of t0. */
export function clockTicks(t0: number, t1: number, n: number, wall0: number): { t: number[]; labels: string[] } {
  const raw = (t1 - t0) / Math.max(1, n);
  let st: number, digits = 0;
  if (raw <= 0.5) {
    const m = 10 ** Math.floor(Math.log10(raw) + 1e-9);
    st = [1, 2, 5, 10].map(x => x * m).find(x => x >= raw * (1 - 1e-9))!;
    digits = Math.min(9, Math.max(0, -Math.floor(Math.log10(st) + 1e-9)));
  } else { st = STEPS.find(x => x >= raw * (1 - 1e-9)) ?? Math.ceil(raw / 86400) * 86400; if (st >= 60) digits = -1; }
  // counted from local midnight, so 30 s and 15 min steps fall on round times
  const day = new Date(wall0); day.setHours(0, 0, 0, 0);
  const s0 = (wall0 - +day) / 1000, out = { t: [] as number[], labels: [] as string[] };
  for (let k = Math.ceil(s0 / st - 1e-9); ; k++) {
    const s = k * st, t = t0 + (s - s0);
    if (t > t1 + st * 1e-9 || out.t.length > 1000) break;
    out.t.push(t); out.labels.push(label(+day, s, digits));
  }
  return out;
}
/** Seconds `s` after `day` as a label. The fraction comes from `s`, which is exact where a PC time in ms is not. */
function label(day: number, s: number, digits: number): string {
  const k = 10 ** Math.max(0, digits), n = Math.round(s * k), whole = Math.floor(n / k);
  return clockText(day + whole * 1000, Math.min(0, digits)) + (digits > 0 ? `.${String(n - whole * k).padStart(digits, '0')}` : '');
}
