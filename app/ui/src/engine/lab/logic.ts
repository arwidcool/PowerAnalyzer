// The logic lines in the lab worker. The lines of the live stream and of one recording stay held with what was
// decoded, so an ask reads only what is new.
import type { Index } from './core';
import { AGG, type Job, type LabModule, type LabOut, type LogicAsk, type LogicLab } from './protocol.ts';

const CHUNK = 1 << 18, SLICE = 8 << 20, STEP = 4 << 20;
/** Changes of the lines held: 8 bytes each. */
const CHANGES = 4 << 20;

interface Session { lab: LogicLab; dec: string; /** Read from and up to this sample. */ from: number; to: number; /** Asked last. */ at: number }
const sessions = new Map<string, Session>();
let asks = 0;

function session(m: LabModule, of: string): Session {
  let s = sessions.get(of);
  if (!s) {
    // The live stream and a recording, each for the Logic and the Log tab, and an export at most.
    if (sessions.size >= 5) { const old = [...sessions].sort((a, b) => a[1].at - b[1].at)[0]; old[1].lab.free(); sessions.delete(old[0]); }
    s = { lab: new m.LogicLab(CHANGES), dec: '', from: Infinity, to: -Infinity, at: 0 };
    sessions.set(of, s);
  }
  s.at = ++asks;
  return s;
}

export async function runLogic(m: LabModule, job: Job & LogicAsk, index: (key: string, b: Blob) => Promise<Index>, rest: () => Promise<void>, part: (f: number) => void): Promise<LabOut> {
  const t0 = performance.now(), s = session(m, job.of), { lab } = s, src = job.src, info = new Float64Array(8);
  const clear = () => { lab.clear(); s.from = Infinity; s.to = -Infinity; };
  if (job.fresh) clear();
  const dec = job.dec.join();
  if (dec !== s.dec) { if (!lab.setDecoder(job.dec)) throw new Error('Choose the lines first.'); s.dec = dec; }

  if (src.kind === 'stream' && src.parts.length) {
    lab.begin(); lab.alignFirst(src.at);
    for (const b of src.parts) for (let i = 0; i < b.length; i += CHUNK) { lab.feed(b.subarray(i, i + CHUNK), 0, Infinity); await rest(); }
    lab.info(info); s.from = info[0]; s.to = info[1];
    if (job.keep) { lab.prune(s.to - job.keep); lab.info(info); s.from = info[0]; }
  } else if (src.kind === 'file') {
    if (job.lo < s.from || job.lo > s.to) clear();
    else if (job.keep !== undefined && job.lo - job.keep > s.from) { lab.prune(job.lo - job.keep); s.from = job.lo - job.keep; }
    if (job.hi > s.to) await readFile(src, isFinite(s.to) ? s.to : job.lo - job.ahead);
  }

  /** Reads on from sample `from`. What is held already is passed over by the engine. */
  async function readFile(f: typeof src & { kind: 'file' }, from: number) {
    const ix = await index(f.key, f.blob);
    let start0 = isFinite(s.to) ? s.from : Math.max(0, from);
    lab.begin(); lab.setShift(f.shift);
    const need = AGG * (from - f.shift - 20_000), p = [...ix.at].reverse().find(q => q.agg <= need);
    let byte = p?.byte ?? ix.head, done = false;
    if (p) lab.seek(p.run, p.agg);
    const pl = new Float64Array(3), size = f.blob.size, start = byte;
    try {
      while (byte < size && !done) {
        const b = new Uint8Array(await f.blob.slice(byte, byte + SLICE).arrayBuffer());
        for (let i = 0; i < b.length && !done; i += CHUNK) {
          const c = b.subarray(i, i + CHUNK);
          done = lab.feed(c, from, job.hi);
          byte += c.length;
          lab.place(pl);
          const at = byte - pl[2];
          if (!done && pl[0] >= 0 && at - (ix.at[ix.at.length - 1]?.byte ?? ix.head) >= STEP) ix.at.push({ byte: at, run: pl[0], agg: pl[1] });
          await rest();
        }
        part((byte - start) / (size - start));
      }
      s.to = job.hi;
    } catch (e) {
      lab.info(info);
      // Stopped before its first sample: nothing is held, and the end the lab tells is that of what was there before.
      if (info[2]) s.to = info[1]; else { clear(); start0 = Infinity; }
      throw e;
    } finally { s.from = start0; }
  }

  lab.info(info);
  if (src.kind === 'file' && info[7] > 1) throw new Error('The recording holds several runs.');
  const have = new Float64Array(4); lab.have(job.lo, job.hi, have);
  const out: LabOut = { cover: { first: info[0], last: info[1], valid: have[0], lost: 0, none: 0 }, ms: 0, logic: {
    first: info[0], last: info[1], changes: info[2], full: info[3] > 0, baud: info[4], clock: info[5], glitches: info[6],
    ok: have[0], none: have[1], holes: have[2], mask: have[3],
  } };
  const o = out.logic!;
  if (job.view) {
    const { from, per, n, items } = job.view, to = from + per * n, count = lab.count(from, to);
    const v = o.view = { from, per, high: new Uint8Array(n), low: new Uint8Array(n), flag: new Uint8Array(n), items: null as Float64Array | null, count, bands: [] as Uint8Array[] };
    lab.columns(from, per, v.high, v.low, v.flag);
    if (count <= items) { v.items = new Float64Array(6 * count); lab.items(from, to, 0, v.items); }
    else for (const lane of [0, 1]) { const b = new Uint8Array(n); lab.band(from, per, lane, b); v.bands.push(b); }
  }
  if (job.list !== undefined) {
    const a = Math.max(info[0], job.since ?? info[0]), total = lab.count(a, info[1]), n = Math.min(total, job.list), items = new Float64Array(6 * n);
    lab.items(a, info[1], total - n, items);
    o.list = { items, total };
  }
  if (job.shares) { o.shares = new Float32Array(8 * job.shares.n); lab.shares(job.shares.from, job.shares.per, o.shares); }
  out.ms = performance.now() - t0;
  return out;
}
