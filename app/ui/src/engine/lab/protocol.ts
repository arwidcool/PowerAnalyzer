// Messages between the window and the lab worker (core.ts): the sums of the Math, Measure and Spectrum tabs.

/** Rows with a time in seconds, each one raw sample or the mean of `dt` seconds. */
/** `gap`: 0 a value, 1 lost samples in it, 2 a pause of the unit of 100 µs at most, 3 longer without a value, not lost. */
export interface Rows { t: Float64Array; i: Float64Array; v: Float64Array; p: Float64Array; gap: Uint8Array; range: Int8Array;
  /** Current and power for charge and energy: the row's short pauses counted in. */ ic: Float64Array; pc: Float64Array }
/** A frame's start: byte behind the file's header, run, time in 0.25 us. */
export interface Place { byte: number; run: number; agg: number }
/** 0.25 us in a sample of 2.5 us. */
export const AGG = 10;
/** Where the samples come from. `at`: stream sample of the first point. `hold`: keep these bytes for later `held` jobs. */
export type Source =
  | { kind: 'stream'; parts: Uint8Array[]; at: number; hold: boolean }
  | { kind: 'held' }
  | { kind: 'file'; blob: Blob; key: string; shift: number; /** The last known place before what is wanted. */ near?: Place }
  | { kind: 'rows'; parts: Rows[] };

export type What =
  | { what: 'math'; /** Null: not run. */ progs: (Float64Array | null)[]; cols: number }
  | { what: 'measure'; levels: [number, number, number] }
  /** `lens`: segment lengths to try, longest first. `hz`: highest line. `win`, `hold`: specmath.ts, 0 when left out. */
  | { what: 'spectrum'; channel: 0 | 1; lens: number[]; hz: number; win?: number; hold?: number };

/** The logic lines and their decoder (core of it: logic.ts). Times in samples of the stream or recording. */
export interface LogicAsk {
  what: 'logic';
  /** The stream or recording the lines belong to. What was read of it stays held for the next ask. */
  of: string;
  /** Drop what is held first. */
  fresh?: boolean;
  /** pa-wasm logic.rs `setDecoder`. */
  dec: Float64Array;
  /** Live: samples kept. */
  keep?: number;
  /** Levels in `n` columns of `per` samples from `from`, with the decoded bytes in them when they fit. */
  view?: { from: number; per: number; n: number; items: number };
  /** The newest decoded items of all that is held. */
  list?: number;
  /** The list holds only items that end after this sample. */
  since?: number;
  /** Share of the time each line was high in `n` steps of `per` samples, for a CSV file. */
  shares?: { from: number; per: number; n: number };
}
/** Six numbers per item: start, end, kind, lane, value, errors (pa-dsp logic). */
export interface LogicOut {
  /** Samples held. */
  first: number; last: number; changes: number; full: boolean; baud: number; clock: number; glitches: number;
  /** In the span asked for: samples with levels, without, holes, lines that were read. */
  ok: number; none: number; holes: number; mask: number;
  view?: { from: number; per: number; high: Uint8Array; low: Uint8Array; flag: Uint8Array; items: Float64Array | null; count: number; bands: Uint8Array[] };
  list?: { items: Float64Array; total: number };
  shares?: Float32Array;
}

/** The span `lo` up to `hi` in samples of `dt` seconds, read from `ahead` samples earlier. */
export type Job = (What | LogicAsk) & { lo: number; hi: number; ahead: number; dt: number; src: Source; /** engine/alone.ts, set by client.ts. */ alone?: number | null };

export interface Cover { /** First and last sample read in the span. */ first: number; last: number; valid: number; lost: number;
  /** Samples in runs over 100 µs the unit did not measure. */ none: number }
export interface MathOut { mn: Float64Array; mx: Float64Array; last: number; mean: number; min: number; max: number; n: number; bad: number }
export interface LabOut {
  cover: Cover;
  math?: (MathOut | null)[];
  /** 18 numbers for each of current, voltage and power: pa-dsp measure.rs `Channel::out`. */
  measure?: Float64Array;
  /** `noise`: noise width in lines. `peaks`: the strongest first. */
  spectrum?: { rms: Float64Array; df: number; segments: number; seconds: number; noise: number; /** Single samples not measured, filled in. */ filled: number; peaks: { f: number; a: number; k: number }[] };
  logic?: LogicOut;
  ms: number;
}

export type ToLab = { k: 'run'; n: number; wasm: string; job: Job } | { k: 'stop'; n: number };
export type FromLab = { k: 'done'; n: number; out: LabOut } | { k: 'failed'; n: number; error: string } | { k: 'part'; n: number; f: number };

/** The Lab class of pa-wasm (crates/pa-wasm/src/lab.rs). */
export interface Lab {
  addFormula(prog: Float64Array, cols: number): boolean;
  setMeasure(a: number, v: number, w: number): void;
  setSpectrum(channel: number, len: number, lines: number, window: number, hold: number): boolean;
  setAlone(on: boolean, more: number): void;
  alignFirst(at: number): void; setShift(s: number): void; seek(run: number, agg: number): void; place(out: Float64Array): void;
  feed(b: Uint8Array): boolean;
  rows(k: Float64Array, i: Float64Array, v: Float64Array, p: Float64Array, ok: Uint8Array, range: Int8Array, ic: Float64Array, pc: Float64Array): void;
  finish(): boolean; covered(out: Float64Array): void;
  formula(n: number, mn: Float64Array, mx: Float64Array, figures: Float64Array): void;
  measureOut(out: Float64Array): void; spectrumOut(out: Float64Array, info: Float64Array): number;
  free(): void;
}
/** The LogicLab class of pa-wasm (crates/pa-wasm/src/logic.rs). */
export interface LogicLab {
  clear(): void; begin(): void; alignFirst(at: number): void; setShift(s: number): void; seek(run: number, agg: number): void; place(out: Float64Array): void;
  feed(b: Uint8Array, lo: number, hi: number): boolean; prune(t: number): void; setDecoder(c: Float64Array): boolean;
  info(out: Float64Array): void; have(a: number, b: number, out: Float64Array): void;
  columns(from: number, per: number, high: Uint8Array, low: Uint8Array, flag: Uint8Array): void;
  band(from: number, per: number, lane: number, out: Uint8Array): void;
  count(a: number, b: number): number; items(a: number, b: number, skip: number, out: Float64Array): number;
  shares(from: number, per: number, out: Float32Array): void;
  free(): void;
}
export interface LabModule { LogicLab: { new (max: number): LogicLab }; Lab: { new (lo: number, hi: number, ahead: number, dt: number): Lab; measureSize(): number } }
