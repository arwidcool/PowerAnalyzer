// The raw stream bytes of the live view: the newest in memory, older ones on the disk (cold.ts), oldest out only when
// the disk's share is full. Without a disk store all of it stays in memory, for the last minutes.
import { join, pick, type Block, type Store } from './cold.ts';

/** Bytes to read, now or from the disk. Null: gone since. */
export type Part = Uint8Array | (() => Promise<Uint8Array | null>);
interface Chunk { b: Uint8Array; t0: number; t1: number }
interface Cold { n: number; size: number; t0: number; t1: number }
export interface Limits { /** Bytes in memory beside a disk. */ hot: number; /** Bytes on the disk. */ disk: number; /** Bytes and seconds in memory without one. */ mem: number; hold: number; block: number }

const CACHE = 6;

export class RawKeep {
  hot: Chunk[] = []; cold: Cold[] = [];
  private hotBytes = 0; private coldBytes = 0; private next = 0; private busy = false; private life = 0; private bad = 0;
  private cache = new Map<number, Promise<Block | null>>();
  private lim: Limits; store: Store | null;
  constructor(lim: Limits, store: Store | null = null) { this.lim = lim; this.store = store; }

  /** For the page tests: chunks and bytes in memory, blocks and bytes on the disk. */
  get size() { return { chunks: this.hot.length, hot: this.hotBytes, blocks: this.cold.length, cold: this.coldBytes, held: new Set(this.hot.map(c => c.b.buffer)).size, buffers: [...new Set(this.hot.map(c => c.b.buffer))].reduce((n, b) => n + b.byteLength, 0) }; }

  /** Another unit: nothing of this stays. */
  clear() {
    this.life++; this.hot = []; this.hotBytes = this.coldBytes = 0; this.cache.clear();
    if (this.cold.length) { this.cold = []; void this.store?.drop(0, this.next - 1).catch(() => { /* removed at the next start */ }); }
  }
  push(b: Uint8Array, t0: number, t1: number) { this.hot.push({ b, t0, t1 }); this.hotBytes += b.length; }

  /** Moves and drops what is over a limit. `keep`: chunks a still view needs. */
  trim(now: number, keep: (c: { t0: number; t1: number }) => boolean) {
    if (this.store) {
      let k = 0;
      // What a still view shows stays a while longer, not for hours.
      while (k < this.cold.length && this.coldBytes > this.lim.disk && (!keep(this.cold[k]) || this.coldBytes > this.lim.disk * 1.25)) this.coldBytes -= this.cold[k++].size;
      if (k) { const o = this.cold.splice(0, k); for (const c of o) this.cache.delete(c.n); void this.store.drop(o[0].n, o[k - 1].n).catch(() => { /* removed at the next start */ }); }
      if (!this.busy && this.hotBytes > this.lim.hot + this.lim.block) void this.move();
      if (this.hotBytes <= this.lim.mem) return;
    }
    let old = 0, over = this.hotBytes - this.lim.mem; const r = this.hot, held: Chunk[] = [];
    for (; old < r.length && ((!this.store && r[old].t1 < now - this.lim.hold) || over > 0); old++) {
      over -= r[old].b.length;
      if (keep(r[old])) held.push(r[old]); else this.hotBytes -= r[old].b.length;
    }
    if (old > held.length) r.splice(0, old, ...held);
  }
  /** The oldest block of the memory to the disk. It leaves the memory once it is written. */
  private async move() {
    this.busy = true;
    const life = this.life, c: Chunk[] = []; let size = 0;
    for (const x of this.hot) { if (size >= this.lim.block) break; c.push(x); size += x.b.length; }
    const n = this.next++;
    try {
      await this.store!.put(n, join(c));
      if (life !== this.life) { void this.store!.drop(n, n).catch(() => { /* removed at the next start */ }); return; }
      // The memory can have been full before the disk had it: some of them are out of it already.
      const on = new Set(c); this.hot = this.hot.filter(x => !on.has(x) || (this.hotBytes -= x.b.length, false)); this.bad = 0;
      this.cold.push({ n, size, t0: c[0].t0, t1: c[c.length - 1].t1 }); this.coldBytes += size;
    } catch (e) {
      // Full: from now on what is there is the limit. No room at all: memory only.
      if (this.bad++ === 0) console.warn('Raw samples to the disk:', e);
      if (this.coldBytes > this.lim.block * 8) this.lim = { ...this.lim, disk: this.coldBytes - this.lim.block * 4 };
      else if (this.bad > 3 && life === this.life) { if (this.cold.length) void this.store!.drop(0, n).catch(() => { /* removed at the next start */ }); this.cold = []; this.coldBytes = 0; this.cache.clear(); this.store = null; }
    } finally { this.busy = false; }
  }

  private load(n: number): Promise<Block | null> {
    let p = this.cache.get(n);
    if (p) this.cache.delete(n);
    else p = this.store!.get(n).catch(e => { console.error('Raw samples from the disk:', e); this.cache.delete(n); return null; });
    this.cache.set(n, p);
    if (this.cache.size > CACHE) this.cache.delete(this.cache.keys().next().value!);
    return p;
  }
  /** What overlaps a to b, and when the first of it starts. */
  parts(a: number, b: number): { parts: Part[]; t0: number } {
    const is = (t0: number, t1: number) => t1 >= a && t0 <= b;
    const c = this.cold.filter(x => is(x.t0, x.t1)), h = this.hot.filter(x => is(x.t0, x.t1));
    return { parts: [...c.map(x => async () => { const k = await this.load(x.n); return k && pick(k, is); }), ...h.map(x => x.b)], t0: c[0]?.t0 ?? h[0]?.t0 ?? NaN };
  }
  /** The same read. Empty when a part is gone. */
  async bytes(a: number, b: number): Promise<Uint8Array[]> {
    const r = await Promise.all(this.parts(a, b).parts.map(p => (typeof p === 'function' ? p() : p)));
    return r.every(x => x) ? (r as Uint8Array[]).filter(x => x.length) : [];
  }
  /** Start of the raw samples: from here on without a hole, and an older part a still view keeps. */
  from(keep: (c: { t0: number; t1: number }) => boolean): { t0: number; kept: [number, number] | null } {
    const all: { t0: number; t1: number }[] = [...this.cold, ...this.hot];
    // The start of the part without a hole that ends at `i`.
    const back = (i: number) => { while (i > 0 && all[i].t0 - all[i - 1].t1 < 1e-6) i--; return i; };
    if (!all.length) return { t0: NaN, kept: null };
    const i = back(all.length - 1);
    // Before a hole (a disk slower than the stream, no disk): the part a still view keeps, else the newest there.
    for (let b = i - 1; b >= 0;) { const a = back(b); if (all.slice(a, b + 1).some(keep)) return { t0: all[i].t0, kept: [all[a].t0, all[b].t1] }; b = a - 1; }
    return { t0: all[i].t0, kept: i ? [all[back(i - 1)].t0, all[i - 1].t1] : null };
  }
}
