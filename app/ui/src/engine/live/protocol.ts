// Messages between the window and the live core (core.ts), which runs in a worker.
import type { Hist } from '../hist';
import type { Bins } from './detail';
import type { TimeWatch } from '@/state/trigtime';
import type { Pause } from '@/state/losswatch';

/** `id`: the link the message belongs to. Messages of a link closed since are dropped. */
export type ToCore =
  | { k: 'open'; id: number; kind: 'demo' | 'device' | 'bytes'; host: string; search: string; wasm: string; /** Longest wait for each socket, ms. */ wait?: number }
  /** The link only: the history stays for the same unit's next one. */
  | { k: 'close' }
  | { k: 'scpi'; id: number; n: number; line: string }
  /** Desktop: stream bytes the window pulled from Rust. */
  | { k: 'bytes'; id: number; b: Uint8Array }
  /** Points for the plot beside the history; rate 0: none. */
  | { k: 'view'; v: number; rate: number; avg: number; /** Only the last `keep` seconds are ever in sight. 0: all of it. */ keep: number;
    /** Seconds back the points are made from the raw samples held, where the history has none of this pick. */ back?: number }
  /** Send the raw bytes too, for a browser recording. */
  | { k: 'rec'; on: boolean }
  /** Logic line whose edges come with the rows, -1 none. */
  | { k: 'watch'; line: number }
  /** Time watched for the trigger, null none. */
  | { k: 'time'; w: TimeWatch | null }
  /** engine/alone.ts */
  | { k: 'alone'; f: number | null }
  | { k: 'reset' }
  | { k: 'count'; on: boolean }
  | { k: 'cut'; n: number; t0: number; t1: number }
  /** Stream time of a frame number, for a recording's start. */
  | { k: 'seq'; n: number; seq: number }
  /** Stream times of sample numbers of the unit. */
  | { k: 'place'; n: number; run: number; at: number[] }
  | { k: 'hist'; n: number; t0: number; t1: number }
  /** The drawn points of a still view again, from the raw samples, `per` samples to a bin. A newer one stops it. */
  | { k: 'bins'; n: number; t0: number; t1: number; per: number; rate: number; avg: number; /** Read ahead: gives way to a view's own. */ ahead?: boolean }
  /** Figures over every sample of a span. */
  | { k: 'span'; n: number; t0: number; t1: number }
  /** The step of the current nearest to `t`, at most `tol` seconds off. */
  | { k: 'edge'; n: number; t: number; tol: number }
  /** Raw samples of this span stay while the view stands still. */
  | { k: 'pin'; at: [number, number] | null }
  /** Row buffers to fill again. */
  | { k: 'back'; rows: Float64Array | null; vt: Float64Array | null; vy: Float32Array | null };

export interface Batch { k: 'rows'; /** state/ownspan.ts */ own: Float64Array | null; /** state/relays.ts */ relays: Float64Array | null; id: number; n: number; rows: Float64Array; v: number; vn: number; /** Points were left out before these. */ vcut: boolean;
  /** New points of the view before, while the view `v` is still being filled. */ prev: { v: number; n: number; cut: boolean; t: Float64Array; y: Float32Array } | null; /** The points of the raw samples held are still being made. */ vfill?: boolean; vt: Float64Array | null; vy: Float32Array | null;
  /** Samples lost since the batch before, seen at `t` seconds, and the reader's pauses since then. */
  loss: { t: number; n: number } | null; pauses: Pause[] | null;
  tot: Float64Array; cnt: Float64Array; unc: boolean; bytes: number;
  /** Raw samples are held from here on, seconds. */
  rawFrom: number; /** Older ones a still view keeps. */ rawKept: [number, number] | null;
  /** Edges of the watched line: sample, negative for a fall. */
  edges: Float64Array | null;
  /** Samples at which the watched time was broken. */
  timed: Float64Array | null }
/** Seconds of raw samples the core holds where the browser has no disk for them. */
export const RAW_HOLD = 480;
/** Each [mean, min, max]. */
export interface SpanFig { a: [number, number, number]; v: [number, number, number]; p: [number, number, number]; dur: number; n: number; gaps: number; lost: number; skipped: number; unmeasured: number; q: number; e: number; /** Finest range a current in it was measured in, -1 none. */ fine: number }
export type FromCore =
  /** Null: the raw samples are gone. `late`: a newer request took its place. */
  | { k: 'bins'; n: number; bins: Bins | null; late: boolean; failed?: boolean }
  | { k: 'span'; n: number; fig: SpanFig | null }
  | { k: 'opened'; id: number; where: string; kept: boolean }
  | { k: 'failed'; id: number; error: string }
  /** The stream of this link stopped coming. */
  | { k: 'lost'; id: number }
  /** The unit says that a setting changed. */
  | { k: 'changed'; id: number }
  | { k: 'answer'; id: number; n: number; text: string; error?: string; code?: number }
  | Batch
  | { k: 'raw'; id: number; b: Uint8Array }
  /** `at`: stream time of the first frame in `parts`, NaN once too old. */
  | { k: 'cut'; n: number; parts: Uint8Array[]; at: number }
  | { k: 'seq'; n: number; t: number }
  | { k: 'place'; n: number; t: number[] }
  /** `t` null: no step there. `gone`: no raw samples to look in. */
  | { k: 'edge'; n: number; t: number | null; gone: boolean }
  | { k: 'hist'; n: number; h: Hist | null; error?: string };
