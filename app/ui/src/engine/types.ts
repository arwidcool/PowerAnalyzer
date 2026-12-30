/** Contract of the pa-wasm Processor (crates/pa-wasm/src/lib.rs). One row = 18 numbers.
 *  P is the exact mean of v*i per raw sample in the row, PMin/PMax its extremes, N the valid samples behind the row.
 *  A mean over several rows is sum(mean * N) / sum(N): never a plain mean of rows, never mean V times mean I.
 *  Lost, Skipped and Unmeasured count every point without a value, each once. Those beyond |Gaps| are pauses of 100 µs
 *  at most: N and they are the time the row covers. FillA and FillP: what those count for charge and energy, the sum over
 *  them of the mean of the samples beside each pause. Charge of a row: (A * N + FillA) / SPS. */
export { ROW } from './row.ts';
export const enum Col { T, A, AMin, AMax, V, VMin, VMax, Gaps, Range, P, PMin, PMax, N, Lost, Skipped, Unmeasured, FillA, FillP }
export const enum Avg { Off = 0, Mean = 1, MinMax = 2 }

export interface Processor {
  feed(bytes: Uint8Array): void;
  /** The end of the data: the last points, held for a frame after them, and the last row, which may be a short one. */
  finish(): void;
  takeLive(out: Float64Array): number;
  takeRecord(out: Float64Array): number;
  /** Time 0 of this reader is sample `offset` of the plot: the blocks of the live rows lie on the plot's grid. */
  setGrid?(offset: number): void;
  setRecord(on: boolean): void;
  /** The current as measured, without the correction. */
  setPlain(on: boolean): void;
  /** The load alone. `more`: what is connected on OUT+, F. */
  setAlone(on: boolean, more: number): void;
  counters(out: Float64Array): void;
  /** Over every raw sample: 0 amps mean, 1 min, 2 max, 3 sd, 4 volts mean, 5 coulombs, 6 joules, 7 gap points,
   *  8 watts mean (exact mean of v*i), 9 valid samples, 10 watts min, 11 watts max, 12 volts min, 13 volts max. */
  totals(out: Float64Array): void;
  resetTotals(): void;
  /** Off: samples no longer add to the totals. */
  setCounting(on: boolean): void;
  uncorrected(): boolean;
  /** Logic line whose edges are kept, -1 none. */
  watchLine(line: number): void;
  /** Edges since the last call: sample number, negative for a fall. */
  takeEdges(): Float64Array;
  /** Trigger on time. `src`: 0 current, 1 voltage, 2 power, 10 to 17 logic line, -1 none. `kind`: 0 longer, 1 shorter, 2 missing. */
  watchTime(src: number, kind: number, high: boolean, level: number, hyst: number, seconds: number): void;
  /** Samples at which the watched time was broken, since the last call. */
  takeTimed(): Float64Array;
  /** First and last sample of each time with the output relay open, since the last call. */
  takeOwn(): Float64Array;
  takeRelays(): Float64Array;
  /** Stream time (s) of a frame sequence number, NaN once too old. */
  seqTime(seq: number): number;
  /** Stream time (s) of a sample number of the unit, NaN when its frame is not here. */
  placeTime(run: number, at: number): number;
  /** Seconds at the end of the newest frame taken in; the rows can be some frames behind it. */
  arrived(): number;
  firstSeq(): number;
  firstTime(): number;
  /** Where the next frame starts: run, position (lab/protocol.ts `Place`), bytes not read yet. */
  place(out: Float64Array): void;
  free?(): void;
}

export interface EngineModule {
  Processor: new (liveRate: number, liveAvg: number, recRate: number, recAvg: number) => Processor;
  version(): string;
}
