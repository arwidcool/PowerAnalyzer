// The course of Repeat start-up, with the unit behind `Io` so that tests can stand in (tests/bootflow.test.mjs).
// The output is run as a sweep runs it: a sequence of one step at the set voltage and limit, which the unit ends by
// itself with the output off, so a lost link or a closed page cannot leave it on. The app switches it off sooner, when
// the on time is in the samples. However it ends, the output goes off.
import { ROW } from '../engine/row.ts';
import { RunAcc, SPS, BASE_LEAST, type BootSet, type RunData } from './bootmath.ts';

/** The unit holds the output this much longer than the on time, should the app be gone. */
export const BACKSTOP = 1;
export interface Engine { feed(b: Uint8Array): void; takeLive(out: Float64Array): number; free?(): void }
export interface Settings { setV: number; limit: number; output: boolean; discharge: boolean }
export interface Io {
  /** Why it must end now (fault, lost link, ...), or null. */
  why(): string | null;
  read(): Promise<Settings | null>;
  /** The sequence is sent and armed, the output stays off. */
  arm(setV: number, limit: number, hold: number): Promise<boolean>;
  on(): Promise<boolean>;
  off(): Promise<boolean>;
  isOff(): Promise<boolean>;
  discharge(on: boolean): Promise<boolean>;
  tap(f: ((b: Uint8Array) => void) | null): void;
  engine(): Promise<Engine>;
  sleep(ms: number): Promise<unknown>;
  now(): number;
}
export interface Raw { chunks: Uint8Array[]; bytes: number }
export interface Flow { stopped: string | null; stop(why: string): void }
export function newFlow(io: Pick<Io, 'off'>): Flow {
  const f: Flow = { stopped: null, stop(why) { if (f.stopped !== null) return; f.stopped = why; void io.off(); } };
  return f;
}

class End extends Error {}
/** Returns why it ended early, '' when every run was made. */
export async function runBoot(io: Io, flow: Flow, set: BootSet, say: { run(r: RunData, raw: Raw): void; at(k: number, part: 'on' | 'off'): void }): Promise<string> {
  const check = () => { const w = flow.stopped ?? io.why(); if (w !== null) throw new End(w); };
  const must = (ok: boolean) => { check(); if (!ok) throw new End('Refused by the unit.'); };
  /** Waits in short steps, so that Stop and a fault are seen at once. */
  const wait = async (seconds: number) => { const end = io.now() + seconds * 1000; while (io.now() < end) { check(); await io.sleep(Math.min(50, end - io.now())); } check(); };
  let disWas: boolean | null = null, isOff = false, made: Engine | null = null;
  const drop = () => { made?.free?.(); made = null; };
  try {
    check();
    const first = await io.read();
    if (!first) throw new End('The unit did not answer.');
    disWas = first.discharge;
    if (first.output) { must(await io.off()); await wait(set.off); }
    isOff = true;
    for (let k = 0; k < set.runs; k++) {
      check();
      const s = await io.read();
      if (!s) throw new End('The unit did not answer.');
      if (s.setV !== first.setV || s.limit !== first.limit) throw new End('The voltage or the limit was changed.');
      if (s.output) throw new End('The output was turned on.');
      if (set.discharge) must(await io.discharge(false));
      say.at(k, 'on');
      const eng = made = await io.engine(), acc = new RunAcc(set.on, first.setV), raw: Raw = { chunks: [], bytes: 0 }, rows = new Float64Array(ROW * 4096);
      let heard = io.now(), full: () => void = () => {};
      const filled = new Promise<void>(r => (full = r));
      io.tap(b => {
        if (acc.done) return;
        raw.chunks.push(b.slice()); raw.bytes += b.length; // the bytes are handed on to the live engine
        eng.feed(b);
        for (let n: number; (n = eng.takeLive(rows)) > 0;) { acc.take(rows, n); heard = io.now(); }
        if (acc.done) full();
      });
      // Samples from before the start: the voltage that stands there, and the calibration the frames carry.
      for (const t = io.now(); acc.before < BASE_LEAST + 0.1 * SPS;) { check(); if (io.now() - t > 3000) throw new End('No data from the unit.'); await io.sleep(20); }
      must(await io.arm(first.setV, first.limit, +(set.on + BACKSTOP).toFixed(3)));
      if (acc.onset !== null) throw new End('The voltage rose before the start.');
      const t = io.now();
      heard = t; isOff = false;
      must(await io.on());
      while (!acc.done) {
        check();
        if (acc.onset === null && io.now() - t > 3000) throw new End('The voltage did not rise.');
        if (io.now() - heard > 2000) throw new End('No data from the unit.');
        await Promise.race([filled, io.sleep(20)]);
      }
      const early = io.now() - t < (set.on + BACKSTOP) * 1000, was = io.isOff(), off = io.off();
      io.tap(null);
      drop();
      if (!await off) throw new End('Output off refused. Check the output.');
      isOff = true;
      if (await was && early) throw new End('The output was turned off.');
      check(); // a fault during the run: it is not kept
      say.run(acc.result(), raw);
      if (k + 1 === set.runs) break;
      say.at(k, 'off');
      if (set.discharge) must(await io.discharge(true));
      await wait(set.off);
    }
    return '';
  } catch (e) {
    return flow.stopped ?? (e instanceof End ? e.message : (e as Error).message);
  } finally {
    io.tap(null);
    drop();
    // Said again: a start that was on its way when Stop came is taken back here.
    if (!isOff || flow.stopped !== null) await io.off();
    if (set.discharge && disWas !== null) await io.discharge(disWas);
  }
}
