// The lab: runs one job at a time over raw samples with the engine's Lab class. It lives in a worker of its own, so
// neither the window nor the live stream waits for it.
import { AGG, type Job, type Lab, type LabModule, type LabOut } from './protocol.ts';
import { runLogic } from './logic.ts';
import { alone } from '../alone.ts';
import { strongest } from '../../state/specmath.ts';

/** What pa-wasm lab.rs takes for each kind of gap (Source `gap`). */
const ROW_CODE = [1, 0, 2, 3];
const CHUNK = 1 << 18, SLICE = 8 << 20, STEP = 4 << 20;
export class Stopped extends Error {}

/** Places in a recording already read: a later look at a part of it starts there, not at the front. */
export interface Index { head: number; at: { byte: number; run: number; agg: number }[] }
const indexes = new Map<string, Index>();
/** Live samples kept for a view that stands still. */
let held: { parts: Uint8Array[]; at: number } | null = null;

/** Places read so far in this recording. */
const indexOf = async (key: string, b: Blob): Promise<Index> => {
  let ix = indexes.get(key);
  if (!ix) { ix = { head: await headLen(b), at: [] }; indexes.set(key, ix); }
  return ix;
};
async function headLen(b: Blob): Promise<number> {
  const h = new Uint8Array(await b.slice(0, 65536).arrayBuffer()), k = h.indexOf(10, h.indexOf(10) + 1);
  if (k < 0) throw new Error('Recording header is damaged.');
  return k + 1;
}

/** `rest` lets messages in and throws Stopped when the job is no longer wanted. `part`: share read so far. */
export async function runJob(m: LabModule, job: Job, rest: () => Promise<void>, part: (f: number) => void = () => {}): Promise<LabOut> {
  const t0 = performance.now();
  if (job.what === 'logic') return runLogic(m, job, indexOf, rest, part);
  let src = job.src;
  if (src.kind === 'stream' && src.hold) held = { parts: src.parts, at: src.at };
  if (src.kind === 'held') {
    if (!held) throw new Error('The samples are gone.');
    src = { kind: 'stream', hold: false, ...held };
  }

  async function read(lab: Lab) {
    if (src.kind === 'held') return;
    if (src.kind === 'rows') {
      for (const r of src.parts) {
        // The small addition keeps a time that is a hair under a whole number of samples from falling back by one.
        lab.rows(r.t.map(t => Math.floor(t / job.dt + 0.01)), r.i, r.v, r.p, r.gap.map(g => ROW_CODE[g]), r.range, r.ic, r.pc);
        await rest();
      }
      return;
    }
    if (src.kind === 'stream') {
      lab.alignFirst(src.at);
      for (const b of src.parts) for (let i = 0; i < b.length; i += CHUNK) { if (lab.feed(b.subarray(i, i + CHUNK))) return; await rest(); }
      return;
    }
    let ix = indexes.get(src.key);
    if (!ix) { ix = { head: await headLen(src.blob), at: [] }; indexes.set(src.key, ix); }
    lab.setShift(src.shift);
    // 20 000 points before what is needed: whole frames before the first one read.
    const need = AGG * (job.lo - job.ahead - src.shift - 20_000), near = src.near && src.near.agg <= need ? { ...src.near, byte: src.near.byte + ix.head } : undefined;
    let from = [...ix.at].reverse().find(p => p.agg <= need);
    if (near && near.byte > (from?.byte ?? 0)) from = near;
    let byte = from?.byte ?? ix.head;
    if (from) lab.seek(from.run, from.agg);
    const pl = new Float64Array(3), size = src.blob.size, start = byte;
    while (byte < size) {
      const b = new Uint8Array(await src.blob.slice(byte, byte + SLICE).arrayBuffer());
      for (let i = 0; i < b.length; i += CHUNK) {
        const c = b.subarray(i, i + CHUNK), over = lab.feed(c);
        byte += c.length;
        if (over) return;
        lab.place(pl);
        const at = byte - pl[2];
        if (!near && pl[0] >= 0 && at - (ix.at[ix.at.length - 1]?.byte ?? ix.head) >= STEP) ix.at.push({ byte: at, run: pl[0], agg: pl[1] });
        await rest();
      }
      part((byte - start) / (size - start));
    }
  }

  async function go(set: (lab: Lab) => void, take: (lab: Lab, out: LabOut) => void): Promise<LabOut> {
    const lab = alone(new m.Lab(job.lo, job.hi, job.ahead, job.dt), job.alone ?? null);
    try {
      set(lab);
      do { await rest(); await read(lab); } while (lab.finish());
      const c = new Float64Array(6); lab.covered(c);
      if (c[4] > 1) throw new Error('The recording holds several runs.');
      const out: LabOut = { cover: { first: c[0], last: c[1], valid: c[2], lost: c[3], none: c[5] }, ms: 0 };
      take(lab, out);
      out.ms = performance.now() - t0;
      return out;
    } finally { lab.free(); }
  }

  if (job.what === 'math') {
    // Means can be too coarse for the filter or the window of one: that one is not run.
    let runs: boolean[] = [];
    return go(lab => { runs = job.progs.map(p => !!p && lab.addFormula(p, job.cols)); }, (lab, out) => {
      let n = -1;
      out.math = job.progs.map((_, k) => {
        if (!runs[k]) return null;
        n++;
        const mn = new Float64Array(job.cols), mx = new Float64Array(job.cols), f = new Float64Array(6);
        lab.formula(n, mn, mx, f);
        return { mn, mx, last: f[0], mean: f[1], min: f[2], max: f[3], n: f[4], bad: f[5] };
      });
    });
  }
  if (job.what === 'measure') {
    return go(lab => lab.setMeasure(...job.levels), (lab, out) => { out.measure = new Float64Array(m.Lab.measureSize()); lab.measureOut(out.measure); });
  }
  // The longest segment that finds room between the gaps.
  let out: LabOut | null = null;
  for (const len of job.lens) {
    const df = 1 / (len * job.dt), lines = Math.round(job.hz / df) + 1;
    out = await go(lab => { if (!lab.setSpectrum(job.channel, len, lines, job.win ?? 0, job.hold ?? 0)) throw new Error(`No spectrum of ${len} samples.`); }, (lab, o) => {
      const rms = new Float64Array(lines), info = new Float64Array(4), n = lab.spectrumOut(rms, info);
      const r = rms.subarray(0, n);
      o.spectrum = { rms: r, df, segments: info[0], seconds: info[1] * job.dt, noise: info[2], filled: info[3], peaks: info[0] > 0 ? strongest(r, df, 40, job.win ?? 0) : [] };
    });
    if (out.spectrum!.segments > 0) break;
  }
  if (!out) throw new Error('No data.');
  return out;
}
