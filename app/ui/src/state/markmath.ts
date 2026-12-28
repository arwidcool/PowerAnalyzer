// Marks: a moment of a plot with a text. Pure, tests/marks.test.mjs.
export interface Mark { id: number; tab: number; t: number; text: string }
/** As kept in a file: seconds from the first sample. */
export interface KeptMark { t: number; text: string }

export const MAX_MARKS = 200, MAX_TEXT = 80;
export const cleanText = (s: string) => Array.from(s.replace(/\s+/g, ' ').trim()).slice(0, MAX_TEXT).join('');
export const inOrder = <T extends { t: number }>(l: T[]) => [...l].sort((a, b) => a.t - b.t);

/** Marks of `tab` from t0 to t1 as a file keeps them, counted from t0. */
export const keep = (all: Mark[], tab: number, t0: number, t1 = Infinity): KeptMark[] =>
  inOrder(all.filter(m => m.tab === tab && m.t >= t0 && m.t <= t1)).map(m => ({ t: +(m.t - t0).toFixed(9), text: m.text }));
/** What a file holds, checked: anyone may have written it. */
export function readKept(v: unknown): KeptMark[] {
  if (!Array.isArray(v)) return [];
  const ok = v.filter(m => m && typeof m.t === 'number' && isFinite(m.t) && typeof m.text === 'string').map(m => ({ t: m.t as number, text: cleanText(m.text as string) }));
  return inOrder(ok).slice(0, MAX_MARKS);
}
/** The next free "Mark n". */
export function nextName(all: Mark[], tab: number): string {
  let n = 0;
  for (const m of all) { const k = m.tab === tab && /^Mark (\d+)$/.exec(m.text); if (k) n = Math.max(n, +k[1]); }
  return `Mark ${n + 1}`;
}

/** Texts for the rows of a table, each once: `upTo(t)` gives the marks before t not given yet, as one CSV cell. */
export function markCells(list: { t: number; text: string }[]) {
  const l = inOrder(list); let i = 0;
  return {
    due: (t: number) => i < l.length && l[i].t < t,
    upTo(t: number): string { const a: string[] = []; while (i < l.length && l[i].t < t) a.push(l[i++].text); return a.length ? `"${a.join(', ').replace(/"/g, '""')}"` : ''; },
  };
}
/** Row of each tag so that none covers another, for tags in order of x. As many rows as `rows`, then row 0 again. */
export function tagRows(x: number[], w: number[], rows: number): number[] {
  const end = new Array(rows).fill(-Infinity);
  return x.map((a, i) => { const r = Math.max(0, end.findIndex(e => a >= e + 4)); end[r] = a + w[i]; return r; });
}

/** The stretches between marks for the Marks tab: each mark to the next, then first to last. */
export interface MarkSpan { key: string; from: string; to: string; t0: number; t1: number; all?: boolean }
export function markSpans(list: { id: number; t: number; text: string }[]): MarkSpan[] {
  const l = inOrder(list), out: MarkSpan[] = [];
  for (let i = 1; i < l.length; i++) if (l[i].t > l[i - 1].t) out.push({ key: `${l[i - 1].id}-${l[i].id}`, from: l[i - 1].text, to: l[i].text, t0: l[i - 1].t, t1: l[i].t });
  if (out.length > 1) out.push({ key: 'all', from: l[0].text, to: l[l.length - 1].text, t0: l[0].t, t1: l[l.length - 1].t, all: true });
  return out;
}
