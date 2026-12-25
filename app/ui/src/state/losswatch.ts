// Lost samples as notices: the first loss at once, then what was added at most once per HOLD_MS, so a bad link gives a
// list that can be read. Every lost sample is in exactly one notice. Pure, tests/losswatch.test.mjs.
export const HOLD_MS = 10_000;
export class LossWatch {
  private seen = 0; private last = -Infinity;
  /** Samples to tell of now, 0 for none. `total` counts up, and starts again at 0 with a new link. */
  add(total: number, now: number): number {
    if (total < this.seen) { this.seen = 0; this.last = -Infinity; }
    const n = total - this.seen;
    if (!(n > 0) || now - this.last < HOLD_MS) return 0;
    this.seen = total; this.last = now;
    return n;
  }
}

/** A pause of the stream's reader this long is told. The unit holds about 100 ms of samples. */
export const PAUSE_MS = 60, TICK_MS = 20;
/** `at`: its end, ms since 1970. `own`: the reading thread itself stood still. Else it ran and no data came. */
export interface Pause { at: number; ms: number; own: boolean }
/** Runs on the reading thread: a clock turn every TICK_MS tells a thread that stood still from a silent network. */
export class PauseWatch {
  private last = NaN; private turn = NaN;
  tick(now: number) { this.turn = now; }
  /** Data landed at `now`: the pause before it, null when short. */
  data(now: number): Pause | null {
    const ms = now - this.last, own = now - this.turn > ms / 2; this.last = now;
    return ms >= PAUSE_MS ? { at: Date.now(), ms, own } : null;
  }
}

/** Losses this close together are one line of the log, seconds. The reader's pause comes before the hole it made. */
const JOIN_S = 1, PAUSE_BACK_MS = 3000;
/** The log's line for each loss, with the longest pause of the reader just before it. */
export class LossLog {
  private t0 = NaN; private t = NaN; private n = 0; private why: Pause | null = null; private near: Pause[] = [];
  /** Longest pause since the start, and every loss as it came, for tests. */
  readonly all = { longest: null as Pause | null, pauses: [] as Pause[], losses: [] as { at: number; t: number; n: number }[] };
  pause(p: Pause) {
    this.near.push(p); this.all.pauses.push(p); if (this.all.pauses.length > 1000) this.all.pauses.shift();
    if (!(p.ms <= (this.all.longest?.ms ?? 0))) this.all.longest = p;
  }
  /** `more`: the text replaces the line before. */
  loss(t: number, n: number, now: number): { t: number; text: string; more: boolean } {
    const more = t - this.t <= JOIN_S && t >= this.t; this.t = t;
    if (!more) { this.t0 = t; this.n = 0; this.why = null; }
    this.n += n; this.all.losses.push({ at: now, t, n }); if (this.all.losses.length > 1000) this.all.losses.shift();
    this.near = this.near.filter(p => now - p.at < PAUSE_BACK_MS);
    for (const p of this.near) if (!(p.ms <= (this.why?.ms ?? 0))) this.why = p;
    const w = this.why;
    return { t: this.t0, more, text: `${this.n.toLocaleString('en')} ${this.n === 1 ? 'sample' : 'samples'} lost${w ? `, ${w.own ? 'browser paused' : 'no data for'} ${Math.round(w.ms)} ms` : ''}` };
  }
}
