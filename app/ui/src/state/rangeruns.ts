// The RANGE strip as solid runs of columns. Pure: the plot and the tests share it.
import { NO_CURRENT, NOT_MEASURED } from './gapkind.ts';

export interface Run { a: number; b: number; r: number }
/** Runs [a, b) of one range. Zoomed in, most columns hold no sample: they belong to the sample before them. Lost and
 *  skipped samples end a run, a pause of the converter only when it is longer than `bridge` columns. Nothing is drawn
 *  past the data by more than one sample step. `before`: the range of the last row before the view, -1 none, and `row`: how many
 *  columns a row is long. Closer in than one row no column has its own: without them the strip was empty there. */
export function rangeRuns(range: ArrayLike<number>, cols: number, gaps?: ArrayLike<number>, bridge = 0, before = -1, row = 1): Run[] {
  const n = Math.min(cols, range.length), at: number[] = [], out: Run[] = [];
  for (let c = 0; c < n; c++) if (range[c] >= 0) at.push(c);
  const ends = (c: number, short: boolean) => { const k = gaps?.[c] ?? 0; return k !== 0 && k !== NO_CURRENT && !(k === NOT_MEASURED && short); };
  // The pause counts, not the way to the next column with a range: that one may be far where the rows are long.
  const until = (a: number, b: number) => {
    let p = -1, q = -1;
    for (let c = a; c < b; c++) if (gaps?.[c] === NOT_MEASURED) { if (p < 0) p = c; q = c; }
    const short = q - p + 1 <= bridge;
    for (let c = a; c < b; c++) if (ends(c, short)) return c;
    return b;
  };
  if (before >= 0) {
    const b = until(0, at.length ? at[0] : Math.min(n, Math.ceil(row)));
    if (b > 0) out.push({ a: 0, b, r: before });
  }
  let step = Math.max(1, Math.ceil(row));
  for (let k = 1; k < at.length; k++) if (until(at[k - 1] + 1, at[k]) === at[k]) step = Math.max(step, at[k] - at[k - 1]);
  at.forEach((c, k) => {
    let a = c;
    if (k === 0 && !out.length) while (a > 0 && c - a < step - 1 && !ends(a - 1, false)) a--;
    const b = until(c + 1, k + 1 < at.length ? at[k + 1] : Math.min(n, c + step)), q = out[out.length - 1];
    if (q && q.b === a && q.r === range[c]) q.b = b; else out.push({ a, b, r: range[c] });
  });
  return out;
}
