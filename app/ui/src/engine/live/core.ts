// The live engine (BetterSPICE engine/live/core.ts): the link, the decoding, the raw samples of the last minutes and
// what is counted from them. It runs in a worker, so nothing here can hold up the window; the window only gets the
// finished rows. Without workers the same class runs in the window.
import { loadEngine } from '../wasm';
import { Avg, ROW, type EngineModule, type Processor } from '../types';
import { fromRaw } from '../hist';
import { alone, setAloneHere } from '../alone';
import { demoLink } from '@/link/demo';
import { deviceLink } from '@/link/device';
import { reader, rxSocket } from './rx';
import type { Pause } from '@/state/losswatch';
import type { Link } from '@/link/types';
import type { Part } from './rawkeep';
import { RAW_HOLD, type FromCore, type ToCore } from './protocol';
import type { TimeWatch } from '@/state/trigtime';
import { Splice } from './splice';
import { missing, readBins, readSpan, rest, WARM } from './detail';
import { openStore } from './cold';
import { RawKeep } from './rawkeep';
import { findEdge } from '@/state/snapmath';

const SPS = 400_000, BASE_RATE = 10_000;
/** The raw stream bytes as they came, in chunks stamped with the stream time they cover (rawkeep.ts). A zoom, a
 *  selection, trigger captures and the histogram read these, so they hold every raw sample. The newest 37 s are in
 *  memory, over 2 h on the disk. Where the browser has no disk for it: the last RAW_HOLD seconds in memory. */
const SMALL = /Mobi|Android|iPhone|iPad/.test(globalThis.navigator?.userAgent ?? '');
const LIMITS = { hot: 90e6, disk: SMALL ? 2e9 : 20e9, mem: SMALL ? 120e6 : 1280e6, hold: RAW_HOLD, block: 4e6 };
/** At most this much is counted for one histogram, seconds. */
const HIST_MAX = 30;
/** Bytes to a view's engine at once. */
const FEED = 32_768, EMPTY = new Uint8Array(0);
/** Two frames and a bit around a cut: a frame split by a chunk's end, and the voltage the capacitor's slope needs. */
const FRAME_S = 0.006;
/** Rows gathered for one message. */
const POST_MS = 4;
/** Stream data is taken in for this long at a time, then waiting requests get their turn: on a busy PC they came after
 *  seconds of data. While a zoom is read the data waits, at most GIVE_MS and BACKLOG: a long read
 *  left it ever further behind, and a recording with it. */
const TURN_MS = 12, GIVE_MS = 120;
/** With this much waiting (bytes, 0.1 s) a turn is longer: every pause between turns may cost the processor on a busy PC. */
const BACKLOG = 300_000, LONG_MS = 40;
/** How far back any other new view starts: seconds, and points at most. */
const BACK_S = 5, BACK_PTS = 400_000;

/** Times with the output relay open, null for none. */
const ownOf = (p: { takeOwn(): Float64Array }) => { const o = p.takeOwn(); return o.length ? o : null; };
const relaysOf = (p: { takeRelays(): Float64Array }) => { const o = p.takeRelays(); return o.length ? o : null; };
export class LiveCore {
  private eng: EngineModule | null = null;
  private id = 0; private l: Link | null = null; private proc: Processor | null = null;
  /** `todo`: raw bytes this view's engine has not taken yet, oldest first. Null: it takes them as they come. */
  private view: { v: number; proc: Processor; env: boolean; off: number; end: number; per: number; keep: number; todo: Part[] | null; first: boolean } | null = null;
  /** The view before, whole, goes on until the new one has caught up: what it draws stays right to the newest sample. */
  private prev: LiveCore['view'] = null;
  private want: { v: number; rate: number; avg: number; keep: number; back?: number } = { v: 0, rate: 0, avg: 0, keep: 0 }; private watch = -1; private time: TimeWatch | null = null;
  private raw = new RawKeep(LIMITS); private rawEnd = 0;
  private pin: [number, number] | null = null; private binJob = 0; private aheadJob = 0; private reading = 0;
  private queue: (Uint8Array | ToCore)[] = []; private fed = 0; private viewDue = false; private rawFrom = 0; private rawKept: [number, number] | null = null;
  private fresh: Uint8Array[] = []; private bytes = 0; private now = 0; private rec = false; private count = true; private due = false;
  private rows: Float64Array[] = []; private vts: Float64Array[] = []; private vys: Float32Array[] = [];
  private buf = new Float64Array(ROW * 4096);
  private join = new Splice(); private of = '';
  private lost = 0; private rawLost = 0; private skipped = 0; private blank = 0; private pauses: Pause[] = [];
  constructor(private post: (m: FromCore, transfer?: Transferable[]) => void) {
    reader.paused = p => this.pauses.push(p);
    (globalThis as { __paRaw?: unknown }).__paRaw = () => ({ ...this.raw.size, pool: [this.rows, this.vts, this.vys].map(q => [q.length, Math.round(q.reduce((n, x) => n + x.byteLength, 0) / 1e6)]), queue: this.queue.length, fresh: this.fresh.length }); // read by the page tests
    openStore().then(s => { this.raw.store = s; }, () => { /* the last minutes, in memory */ });
  }

  handle(m: ToCore) {
    // These are about the data up to now: they wait in line behind it.
    if (this.queue.length && (m.k === 'rec' || m.k === 'alone' || m.k === 'reset' || m.k === 'cut' || m.k === 'seq' || m.k === 'place' || m.k === 'hist')) { this.queue.push(m); return; }
    this.run(m);
  }
  private run(m: ToCore) {
    switch (m.k) {
      case 'open': void this.open(m); return;
      case 'close': this.unlink(); return;
      case 'bytes': if (m.id === this.id) this.take(m.b); return;
      case 'view': this.want = m; this.viewDue = true; this.wake(); return;
      case 'rec': this.rec = m.on; return;
      case 'count': this.count = m.on; this.proc?.setCounting(m.on); return;
      case 'watch': this.watch = m.line; this.proc?.watchLine(m.line); return;
      case 'time': this.time = m.w; this.watchTime(); return;
      case 'alone': setAloneHere(m.f); this.proc?.setAlone(m.f !== null, m.f ?? 0); return;
      case 'reset': this.proc?.resetTotals(); return;
      case 'cut': void this.cut(m); return;
      case 'seq': this.post({ k: 'seq', n: m.n, t: this.proc?.seqTime(m.seq) ?? NaN }); return;
      case 'place': this.post({ k: 'place', n: m.n, t: m.at.map(a => this.proc?.placeTime(m.run, a) ?? NaN) }); return;
      case 'hist': void this.hist(m); return;
      case 'bins': void this.bins(m); return;
      case 'span': void this.span(m); return;
      case 'edge': void this.edge(m); return;
      case 'pin': this.pin = m.at; return;
      case 'back': if (m.rows) this.rows.push(m.rows); if (m.vt && m.vy) { this.vts.push(m.vt); this.vys.push(m.vy); } return;
      case 'scpi': {
        const { id, n } = m, l = id === this.id ? this.l : null;
        (l ? l.scpi(m.line) : Promise.reject(new Error('Link lost.'))).then(text => this.post({ k: 'answer', id, n, text }),
          (e: Error & { code?: number }) => this.post({ k: 'answer', id, n, text: '', error: e.message, code: e.code }));
      }
    }
  }

  private watchTime() { const w = this.time; this.proc?.watchTime(w?.src ?? -1, w?.kind ?? 0, w?.high ?? true, w?.level ?? 0, w?.hyst ?? 0, w?.seconds ?? 0); }

  /** The link goes, what came over it stays. */
  private unlink() { this.drain(); this.flush(); this.l?.close(); this.l = null; this.id = 0; }
  private close() {
    this.unlink(); this.join = new Splice(); this.skipped = this.blank = 0;
    this.proc?.free?.(); this.proc = null; this.dropViews();
    this.raw.clear(); this.rawFrom = 0; this.rawKept = null; this.queue = []; this.fresh = []; this.pin = null; this.binJob++; this.rawEnd = this.bytes = this.now = 0;
  }

  private async open(m: ToCore & { k: 'open' }) {
    const of = `${m.kind} ${m.host}`, kept = !!this.proc && this.of === of;
    if (kept) this.unlink(); else this.close();
    this.of = of; this.id = m.id;
    try {
      this.eng = await loadEngine(m.wasm);
      const l = m.kind === 'demo' ? demoLink(m.search) : m.kind === 'device' ? await deviceLink(m.host, rxSocket, m.wait) : null;
      if (this.id !== m.id) { l?.close(); return; }
      this.l = l;
      if (kept) this.join.link();
      else { this.proc = alone(new this.eng.Processor(BASE_RATE, Avg.Mean, SPS, Avg.Off)); this.proc.setCounting(this.count); this.proc.watchLine(this.watch); this.watchTime(); this.openView(); }
      l?.onStream(b => { if (this.id === m.id) this.take(b); });
      this.post({ k: 'opened', id: m.id, where: l?.where ?? m.host, kept });
      l?.onChange?.(() => { if (this.id === m.id) this.post({ k: 'changed', id: m.id }); });
      l?.onLost?.(() => { if (this.id === m.id) this.post({ k: 'lost', id: m.id }); });
    } catch (e) { if (this.id === m.id) this.unlink(); this.post({ k: 'failed', id: m.id, error: (e as Error).message }); }
  }

  private dropViews() { this.view?.proc.free?.(); this.prev?.proc.free?.(); this.view = this.prev = null; }
  private openView() {
    this.viewDue = false;
    const w = this.want, old = this.view;
    if (!w.rate || !this.eng || !this.proc) { this.dropViews(); return; }
    this.view = null;
    if (old && !old.todo) { this.prev?.proc.free?.(); this.prev = old; } else old?.proc.free?.();
    const view = this.view = { v: w.v, proc: alone(new this.eng.Processor(w.rate, w.avg, SPS, Avg.Off)), env: w.avg === Avg.MinMax, off: NaN, end: NaN, per: Math.round(SPS / w.rate), keep: w.keep, todo: [] as Part[] | null, first: true };
    // The part in sight again at the new pick, so the plot changes at once. The history holds the extremes of every rate.
    const back = this.rawEnd - (w.keep || w.back || Math.min(BACK_S, BACK_PTS / w.rate));
    if (w.avg !== Avg.MinMax || w.keep) view.todo!.push(...this.raw.parts(back - FRAME_S, Infinity).parts);
    view.todo!.push(...this.fresh);
    void this.fill(view);
  }

  /** The bytes a new view waits for, in slices, so the stream goes on being taken in. Its blocks are put on the grid of the
   *  history first: the same samples make the same point here, in the history and when they are read again. */
  private async fill(view: NonNullable<LiveCore['view']>) {
    let since = performance.now(), gridded = false;
    const on = () => this.view === view;
    try {
      for (let i = 0; on() && i < view.todo!.length; i++) {
        const x = view.todo![i], c = typeof x === 'function' ? await x() : x;
        view.todo![i] = EMPTY;
        if (!c || !on()) continue;
        if (!gridded) {
          const probe = new this.eng!.Processor(BASE_RATE, Avg.Mean, 10, Avg.Off);
          for (let k = 0; k < c.length && probe.firstSeq() < 0; k += FEED) probe.feed(c.subarray(k, k + FEED));
          const off = probe.firstSeq() >= 0 && this.proc ? Math.round((this.proc.seqTime(probe.firstSeq()) - probe.firstTime()) * SPS) : NaN;
          probe.free?.();
          if (off === off) { view.proc.setGrid?.(off); gridded = true; }
        }
        for (let k = 0; on() && k < c.length; k += FEED) {
          view.proc.feed(c.subarray(k, k + FEED));
          if (performance.now() - since > TURN_MS) { this.flush(); await rest(); since = performance.now(); }
        }
      }
    } catch (e) { console.error('Plot rate:', e); }
    if (on()) { view.todo = null; this.flush(); this.prev?.proc.free?.(); this.prev = null; }
  }

  private take(b: Uint8Array) { this.queue.push(b); this.wake(); }
  private wake(ms = POST_MS) { if (!this.due) { this.due = true; setTimeout(() => { this.due = false; this.pump(); }, ms); } }
  /** One turn of the data that waits. */
  private pump() {
    const t = performance.now();
    let i = 0, wait = 0; for (const x of this.queue) if (x instanceof Uint8Array) wait += x.length;
    if (this.reading && wait <= BACKLOG && t - this.fed < GIVE_MS) { this.wake(8); return; }
    if (this.viewDue) this.openView();
    const turn = wait > BACKLOG && !this.reading ? LONG_MS : TURN_MS;
    while (i < this.queue.length) { this.next(this.queue[i++]); if (performance.now() - t >= turn) break; }
    this.queue.splice(0, i);
    this.fed = performance.now(); this.flush();
    if (this.queue.length) this.wake(0);
  }
  private drain() { const q = this.queue; if (!q.length) return; this.queue = []; for (const x of q) this.next(x); this.flush(); }
  private next(x: Uint8Array | ToCore) { if (x instanceof Uint8Array) this.feed(x); else { this.flush(); this.run(x); } }

  private feed(b: Uint8Array) {
    if (!this.proc) return;
    b = this.join.feed(b, performance.now() / 1000);
    if (!b.length) return;
    this.proc.feed(b);
    if (this.view) { if (this.view.todo) this.view.todo.push(b); else this.view.proc.feed(b); }
    this.prev?.proc.feed(b);
    this.fresh.push(b); this.bytes += b.length;
  }

  /** Every row the engine has finished, with the totals so far. */
  private flush() {
    const p = this.proc; if (!p) return;
    let rows = this.rows.pop() ?? new Float64Array(ROW * 512), n = 0;
    for (;;) {
      if (rows.length < (n + 64) * ROW) { const g = new Float64Array(rows.length * 2); g.set(rows); rows = g; }
      const k = p.takeLive(rows.subarray(n * ROW)); if (!k) break;
      n += k;
    }
    if (n) this.now = rows[(n - 1) * ROW] / SPS;
    const chunks = this.fresh; this.fresh = [];
    const end = p.arrived(); // the rows are some frames behind the bytes
    for (const b of chunks) this.raw.push(b, this.rawEnd, end);
    this.rawEnd = end;
    this.trim();
    if (this.rec) for (const b of chunks) { const c = b.slice(); this.post({ k: 'raw', id: this.id, b: c }, [c.buffer]); }
    const tot = new Float64Array(16), cnt = new Float64Array(11); p.totals(tot); p.counters(cnt.subarray(0, 10));
    const w = this.points(this.view, end * SPS), q = this.points(this.prev, end * SPS);
    // Lost is what was dropped on the way. The seconds a unit was away stand beside it, cnt[10]. The engine counts a frame later than its join.
    // All of them at 400,000 a second, as the samples beside them: the engine counts the readings of both channels.
    if (cnt[4] < this.rawLost) this.lost = this.skipped = this.blank = 0; // counted from 0 again
    this.rawLost = cnt[4]; cnt[10] = this.join.awayS; cnt[4] = Math.max(this.lost, Math.round((cnt[4] - this.join.away) * SPS / this.join.sps));
    for (let o = 0; o < n * ROW; o += ROW) { this.skipped += rows[o + 14]; this.blank += rows[o + 15]; }
    cnt[8] = this.skipped; cnt[9] = this.blank;
    const loss = cnt[4] > this.lost ? { t: end, n: cnt[4] - this.lost } : null, pauses = this.pauses.length ? this.pauses : null;
    this.lost = cnt[4]; this.pauses = [];
    const bytes = this.bytes; this.bytes = 0;
    this.post({ k: 'rows', id: this.id, n, rows, v: this.view?.v ?? 0, vn: w?.n ?? 0, vcut: w?.cut ?? false, vfill: !!this.view?.todo, vt: w?.t ?? null, vy: w?.y ?? null, prev: q && q.n ? { v: this.prev!.v, ...q } : null, loss, pauses, tot, cnt, unc: p.uncorrected(), bytes, rawFrom: this.rawFrom, rawKept: this.rawKept, edges: this.watch >= 0 ? p.takeEdges() : null, own: ownOf(p), relays: relaysOf(p), timed: this.time ? p.takeTimed() : null },
      [rows.buffer, ...(w ? [w.t.buffer, w.y.buffer] : []), ...(q && q.n ? [q.t.buffer, q.y.buffer] : [])] as Transferable[]);
  }

  /** What a still view shows stays. */
  private trim() {
    const pin = this.pin, keep = (c: { t0: number; t1: number }) => !!pin && c.t1 >= pin[0] - WARM && c.t0 <= pin[1] + FRAME_S;
    this.raw.trim(this.now, keep);
    const f = this.raw.from(keep), whole = (t: number) => (t > FRAME_S ? t + WARM : 0);
    this.rawFrom = f.t0 === f.t0 ? whole(f.t0) : this.now; this.rawKept = f.kept && [whole(f.kept[0]), f.kept[1]];
  }

  /** New points for the plot at the chosen rate, on the clock of the history. */
  private points(w: LiveCore['view'], now: number) {
    const b = this.buf; if (!w) return null;
    if (!isFinite(w.off)) w.off = Math.round((this.proc!.seqTime(w.proc.firstSeq()) - w.proc.firstTime()) * SPS);
    if (!isFinite(w.off)) { while (w.proc.takeLive(b) > 0) { /* no common frame yet */ } return null; }
    // Behind on a full PC: only what can still be in sight. `cut`: points were left out before these.
    const from = w.keep ? now - w.keep * SPS : -Infinity; let cut = false;
    let t = this.vts.pop() ?? new Float64Array(1024), y = this.vys.pop() ?? new Float32Array(1024 * 7), n = 0;
    for (let k; (k = w.proc.takeLive(b)) > 0;) {
      if (t.length < n + k) { const s = Math.max(t.length * 2, n + k), g = new Float64Array(s), q = new Float32Array(s * 7); g.set(t); q.set(y); t = g; y = q; }
      for (let j = 0; j < k; j++) {
        const o = j * ROW, q = n * 7;
        if (b[o] + w.off < from) { cut = isFinite(w.end); continue; }
        // The first block began before the first bytes: the mean of a part of it is no point of this rate.
        if (w.first) { w.first = false; if (!w.env && w.per > 1 && Math.round(b[o] + w.off) % w.per) continue; }
        t[n] = b[o] + w.off; y[q + 6] = missing(b, o); // 3: only the voltage
        y[q] = b[o + (w.env ? 2 : 1)]; y[q + 1] = b[o + (w.env ? 3 : 1)];
        y[q + 2] = b[o + (w.env ? 5 : 4)]; y[q + 3] = b[o + (w.env ? 6 : 4)];
        y[q + 4] = b[o + (w.env ? 10 : 9)]; y[q + 5] = b[o + (w.env ? 11 : 9)];
        n++;
      }
    }
    if (n) w.end = t[n - 1];
    return { t, y, n, cut };
  }

  private chunks(t0: number, t1: number) { return this.raw.bytes(t0 - FRAME_S, t1 + FRAME_S); }

  /** Raw chunks that overlap t0 to t1, and when the first frame in them was. */
  private async cut(m: ToCore & { k: 'cut' }) {
    const of = this.proc, parts = (await this.chunks(m.t0, m.t1)).map(b => b.slice());
    let at = NaN;
    if (this.eng && parts.length && this.proc === of) {
      const p = new this.eng.Processor(BASE_RATE, Avg.Mean, 10, Avg.Off);
      for (const b of parts) { p.feed(b); if (p.firstSeq() >= 0) break; }
      if (p.firstSeq() >= 0) at = this.proc?.seqTime(p.firstSeq()) ?? NaN;
      p.free?.();
    }
    this.post({ k: 'cut', n: m.n, parts, at }, parts.map(b => b.buffer));
  }

  /** The bytes from WARM before t0 on, and from when they are whole. Null when the span is gone. */
  private held(t0: number, t1: number) {
    const c = this.raw.parts(t0 - WARM, t1 + FRAME_S);
    return c.t0 < t1 ? { parts: c.parts, from: c.t0 <= t0 - WARM / 2 || c.t0 <= FRAME_S ? t0 : c.t0 + WARM } : null;
  }
  private async bins(m: ToCore & { k: 'bins' }) {
    // A turn of the wheel asks many times: only the newest is read. What is read ahead gives way to it.
    const mine = m.ahead ? this.aheadJob + 1 : this.binJob + 1, on = () => (m.ahead ? this.aheadJob === mine && !this.reading : this.binJob === mine);
    this.aheadJob++; if (!m.ahead) { this.binJob++; this.reading++; }
    try { await this.binsRead(m, on); } finally { if (!m.ahead) this.reading--; }
  }
  private async binsRead(m: ToCore & { k: 'bins' }, on: () => boolean) {
    await rest();
    if (!on()) { this.post({ k: 'bins', n: m.n, bins: null, late: true }); return; }
    let failed = false;
    // From before the block the span starts in.
    const id = this.id, h = this.held(m.t0 - 1 / m.rate, m.t1 + 1 / m.rate), p = this.proc;
    const b = h && this.eng && p ? await readBins(this.eng, h.parts, m, Math.max(h.from, m.t0), s => (this.proc === p ? p.seqTime(s) : NaN), () => on() && this.id === id).catch(e => { console.error('Zoom:', e); failed = true; return null; }) : null;
    this.post({ k: 'bins', n: m.n, bins: b, late: !on(), failed }, b ? [b.y.buffer, b.g.buffer, b.r!.buffer] : []);
  }
  private async span(m: ToCore & { k: 'span' }) {
    while (this.reading) await new Promise<void>(r => setTimeout(r, 10)); // a zoom goes first
    const id = this.id, h = this.held(m.t0, m.t1), p = this.proc;
    const fig = h && h.from <= m.t0 && this.eng && p ? await readSpan(this.eng, h.parts, m.t0, m.t1, s => (this.proc === p ? p.seqTime(s) : NaN), () => this.id === id).catch(e => { console.error('Selection:', e); return null; }) : null;
    this.post({ k: 'span', n: m.n, fig });
  }

  private async edge(m: ToCore & { k: 'edge' }) {
    const id = this.id, t0 = Math.max(0, m.t - m.tol), t1 = m.t + m.tol, h = this.held(t0, t1), p = this.proc;
    const b = h && this.eng && p ? await readBins(this.eng, h.parts, { t0, t1, per: 1, rate: SPS, avg: Avg.Off }, h.from, s => (this.proc === p ? p.seqTime(s) : NaN), () => this.id === id).catch(e => { console.error('Snap:', e); return null; }) : null;
    const k = b ? findEdge(b.y.filter((_, i) => i % 6 === 0), m.t * SPS - b.b0) : -1;
    this.post({ k: 'edge', n: m.n, t: b && k >= 0 ? (b.b0 + k) / SPS : null, gone: !b });
  }

  private async hist(m: ToCore & { k: 'hist' }) {
    try {
      const p = this.proc, from = Math.max(m.t0, m.t1 - HIST_MAX), parts = await this.chunks(from, m.t1);
      const h = parts.length ? await fromRaw(parts, from, m.t1, s => (this.proc === p && p ? p.seqTime(s) : NaN), false) : null;
      this.post({ k: 'hist', n: m.n, h });
    } catch (e) { this.post({ k: 'hist', n: m.n, h: null, error: (e as Error).message }); }
  }
}
