// What a held view is drawn from (owner's hard rule: a zoom never shows a lower rate, not for a moment, on a busy PC too).
// Every read of raw samples stays here as a layer. A view takes the layer that is fine enough for it. While that one is
// being read, the finest points there are stay in place: never coarser ones for finer. A read that came too late or
// failed is asked again until it is answered. Pure, tests/zoomstore.test.mjs.
import type { Bins } from '../engine/live/detail';

const SPS = 400_000, LAYERS = 8, BINS_MAX = 2_000_000;
/** A view. `rate`, `avg`: what it shows. `raw`: of each sample, not of means. `step`: samples between the points the plot has there. */
export interface View { id: number; t0: number; t1: number; n: number; rate: number; avg: number; raw: boolean; step: number }
export interface Layer { id: number; t0: number; t1: number; rate: number; avg: number; raw: boolean; bins: Bins }
export interface Ask { key: string; t0: number; t1: number; per: number; rate: number; avg: number; raw: boolean }
/** Seconds read on both sides of a view, and around the pointer ahead of a zoom. */
const MARGIN = 0.2, AHEAD = 0.75;

const own = (v: View) => SPS / v.rate, col = (v: View) => (v.t1 - v.t0) * SPS / v.n;
/** The points there already are what the view shows: at the rate itself, or three or more to a column. */
export const fineEnough = (v: View) => v.step <= own(v) || v.step * 3 <= col(v);

export class ZoomStore {
  private layers: Layer[] = [];
  private asked = ''; private ahead = ''; private got = ''; private fails = 0; private again = 0;
  /** The raw samples of this view are gone. */
  gone = '';

  clear() { this.layers = []; this.asked = this.ahead = this.got = this.gone = ''; this.fails = 0; this.again = 0; }
  private key(v: View) { return `${v.id}|${v.t0}|${v.t1}|${v.n}|${v.rate}|${v.avg}`; }

  /** The layer to draw, null for the points there are. `enough`: nothing finer is needed. */
  pick(v: View): { layer: Layer | null; enough: boolean } {
    if (fineEnough(v)) return { layer: null, enough: true };
    const c = this.layers.filter(l => l.id === v.id && l.t0 <= Math.max(0, v.t0) && l.t1 >= v.t1), most = Math.max(own(v), col(v) / 1.5);
    const good = c.filter(l => l.bins.per <= most && ((l.rate === v.rate && l.avg === v.avg) || (v.raw && l.raw)));
    if (good.length) return { layer: good.reduce((a, b) => (b.bins.per > a.bins.per ? b : a)), enough: true };
    const finer = c.filter(l => l.bins.per < v.step && (v.raw ? l.raw : l.rate === v.rate && l.avg === v.avg));
    return { layer: finer.length ? finer.reduce((a, b) => (b.bins.per < a.bins.per ? b : a)) : null, enough: false };
  }

  /** What to read for the view, null while that is on its way. */
  want(v: View, now: number, end: number): Ask | null {
    const key = this.key(v);
    if (key === this.asked || key === this.got || key === this.gone || now < this.again) return null;
    this.asked = key;
    const m = Math.min(MARGIN, (v.t1 - v.t0) / 2);
    return { key, t0: Math.max(0, v.t0 - m), t1: Math.max(v.t1, Math.min(end, v.t1 + m)), per: Math.max(own(v), Math.floor(col(v) / 3), 1), rate: v.rate, avg: v.avg, raw: v.raw };
  }
  /** Every sample around `t`, read ahead so that a zoom there has them at once. Null when it is there or on its way. */
  around(id: number, t: number, end: number): Ask | null {
    if (this.asked || !(end > 0)) return null;
    const a = Math.max(0, t - AHEAD), b = Math.min(end, t + AHEAD), lo = Math.max(0, t - AHEAD / 3), hi = Math.min(end, t + AHEAD / 3);
    if (!(b > a) || this.layers.some(l => l.id === id && l.raw && l.bins.per === 1 && l.t0 <= lo && l.t1 >= hi)) return null;
    const key = `ahead|${id}|${Math.round(t * 4)}`;
    if (key === this.ahead) return null;
    this.ahead = key;
    return { key, t0: a, t1: b, per: 1, rate: SPS, avg: 0, raw: true };
  }

  /** The answer to `a`. Late or failed: it is asked again with the next drawing. */
  answer(a: Ask, id: number, how: 'read' | 'late' | 'failed' | 'gone', bins: Bins | null, now: number) {
    const mine = a.key === this.asked;
    if (a.key === this.ahead && how !== 'gone') this.ahead = '';
    if (mine) this.asked = '';
    if (how === 'failed') { this.fails++; this.again = now + Math.min(500, 25 * 2 ** this.fails); }
    if (how === 'gone' && mine) this.gone = a.key;
    if (how !== 'read' || !bins) return;
    this.fails = 0; this.again = 0; if (mine) this.got = a.key; // never read twice: nothing finer would come
    this.layers.push({ id, t0: a.t0, t1: a.t1, rate: a.rate, avg: a.avg, raw: a.raw, bins });
    let sum = 0;
    this.layers = this.layers.slice(-LAYERS).reverse().filter((l, i) => (sum += l.bins.n) <= BINS_MAX || i === 0).reverse();
  }
  isGone(v: View) { return this.gone === this.key(v); }
  busy() { return this.asked !== ''; }
}
