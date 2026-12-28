// Why a part of a trace has no value. Pure: the plot, the history, the pyramid and the tests share it.
//
// 1 Lost: the samples never came. 2 Skipped: the unit left them out while it set the voltage. 4 Not measured: the unit
// measured something else, a range change or its own zero. 3 the same for the current alone: the voltage is good.
//
// The engine's rows carry it in two figures (pa-wasm lib.rs): the gap count (below 0: kind 3; a part after the point:
// none of the points was lost) and, for a row with neither a value nor a gap count, the range (-2 skipped, else not
// measured). Such a quiet row marks a plot column only when the whole column has no value: the short pauses of the
// unit's converter are in every trace and are no hole in it.

export const LOST = 1, SKIPPED = 2, NO_CURRENT = 3, NOT_MEASURED = 4;
/** What the hover card, the legend and the log call each kind. */
export const KIND_NAME = ['', 'Lost', 'Skipped', 'Not measured', 'Not measured'];
export const KIND_WHY = ['', 'Samples that never arrived.', 'Left out while the unit set the voltage.', 'The unit changed range or checked its zero or supply.', 'The unit changed range or checked its zero or supply.'];

const F_NOT = 1 / 4096, F_SKIP = 2 / 4096;
const ofCount = (g: number) => { const f = g - Math.floor(g); return !f ? LOST : f === F_SKIP ? SKIPPED : NOT_MEASURED; };
/** The kind of an engine row: its gap count, its valid samples and its range. */
export const rowKind = (gaps: number, cnt: number, range: number) =>
  (gaps < 0 ? NO_CURRENT : gaps > 0 ? ofCount(gaps) : cnt > 0 ? 0 : range === -2 ? SKIPPED : NOT_MEASURED);
/** The kind of a row of a recording (state/capture.ts: `gaps` 1 to 3, the count in `gapN`). */
export const captureKind = (r: { gaps: ArrayLike<number>; gapN: ArrayLike<number>; range: ArrayLike<number> }, i: number) =>
  (r.gaps[i] === 1 ? ofCount(r.gapN[i]) : r.gaps[i] === 3 ? NO_CURRENT : r.gaps[i] === 2 ? (r.range[i] === -2 ? SKIPPED : NOT_MEASURED) : 0);
/** The gap count with the kind put back in it. */
export const withKind = (count: number, kind: number) => Math.floor(count) + (kind === SKIPPED ? F_SKIP : kind === NOT_MEASURED ? F_NOT : 0);

/** The marks the plot shows: without those of kind 3 and 4 when they are off. */
export const shownGaps = (g: Uint8Array, on: boolean) => (on ? g : g.map(k => (k === NO_CURRENT || k === NOT_MEASURED ? 0 : k)));

const RANK = [0, 4, 1, 2, 3];
/** The kind a part shows that holds both: lost before anything else. */
export const worse = (a: number, b: number) => (RANK[b] > RANK[a] ? b : a);

const QUIET = 16;
/** Marks part `c`. `quiet`: a row without a gap count, which counts only where nothing else in the part has a value. */
export function mark(g: Uint8Array, c: number, kind: number, quiet: boolean) {
  const old = g[c];
  if (!quiet) g[c] = old < QUIET ? worse(old, kind) : kind;
  else if (!old || old >= QUIET) g[c] = QUIET + worse(old & 15, kind);
}
/** After the last row: quiet marks stay only on the parts without any value. */
export function settle(g: Uint8Array, empty: (c: number) => boolean) {
  for (let c = 0; c < g.length; c++) if (g[c] >= QUIET) g[c] = empty(c) ? g[c] & 15 : 0;
}
/** The same for parts that are gathered further: they stay quiet. */
export function settleQuiet(g: Uint8Array, empty: (c: number) => boolean) {
  for (let c = 0; c < g.length; c++) if (g[c] >= QUIET && !empty(c)) g[c] = 0;
}
/** The middle of a hole longer than 0.2 s comes without rows (pair.rs): marks the parts between two rows `x0` and `x1` samples
 *  from the first part on. */
export const HOLE = 36_000;
export function markHole(g: Uint8Array, x0: number, x1: number, per: number) {
  for (let c = Math.max(0, Math.floor(x0 / per) + 1), e = Math.min(g.length, Math.floor(x1 / per)); c < e; c++) g[c] = LOST;
}
export const isQuiet = (g: number) => g >= QUIET;
export const kindOf = (g: number) => g & 15;
