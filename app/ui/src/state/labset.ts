// Settings of the Math, Measure and Spectrum tabs, kept like every other "pa." setting and saved in projects.
import { signal, effect } from '@preact/signals';
import { DFS } from './specmath';
import { compile, FormulaError, splitName, type Formula } from './formula';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
const KEYS = ['pa.math', 'pa.measure', 'pa.spectrum'] as const;
function saved(): Record<string, string> {
  const o: Record<string, string> = {};
  if (!automated && typeof localStorage !== 'undefined') for (const k of KEYS) { const v = localStorage.getItem(k); if (v) o[k] = v; }
  return o;
}
const obj = (s: Record<string, string>, k: string): any => { try { return JSON.parse(s[k] ?? 'null'); } catch { return null; } };

/* ---------- Math ---------- */
export interface MathItem { id: number; name: string; src: string; color: string; on: boolean }
export const MATH_COLORS = [1, 2, 3, 4, 5, 6, 7, 8].map(n => `var(--m${n})`);
export const MATH_MAX = MATH_COLORS.length;
const MATH_DEF: MathItem[] = [
  { id: 1, name: 'R', src: 'V / I', color: MATH_COLORS[0], on: true },
  { id: 2, name: 'Q', src: 'integral(I)', color: MATH_COLORS[1], on: true },
  { id: 3, name: 'Irms', src: 'rms(I, 1 s)', color: MATH_COLORS[2], on: false },
];
export const mathItems = signal<MathItem[]>(MATH_DEF);

/** A saved formula that no longer reads keeps its place in the list and shows its fault. */
export function compiled(src: string): Formula | string {
  try { return compile(src); } catch (e) { if (e instanceof FormulaError) return e.message; throw e; }
}
/** Adds "name = formula" or changes item `id`. Returns why not, else null. */
export function putMath(text: string, id: number | null): string | null {
  const all = mathItems.peek();
  try {
    let { name, src } = splitName(text);
    compile(src);
    const old = all.find(x => x.id === id), others = all.filter(x => x.id !== id);
    if (name && others.some(x => x.name === name)) return `${name} is taken.`;
    if (!name) { name = old?.name ?? ''; for (let n = 1; !name; n++) if (!others.some(x => x.name === `M${n}`)) name = `M${n}`; }
    if (old) { mathItems.value = all.map(x => (x === old ? { ...x, name, src } : x)); return null; }
    if (all.length >= MATH_MAX) return `Up to ${MATH_MAX} formulas.`;
    const color = MATH_COLORS.find(c => !all.some(x => x.color === c)) ?? MATH_COLORS[0];
    mathItems.value = [...all, { id: all.reduce((n, x) => Math.max(n, x.id), 0) + 1, name, src, color, on: true }];
    return null;
  } catch (e) { if (e instanceof FormulaError) return e.message; throw e; }
}

/* ---------- Measure ---------- */
export type RowId = 'mean' | 'rms' | 'min' | 'max' | 'pp' | 'freq' | 'duty' | 'rise' | 'fall' | 'settle';
export const ROWS: [RowId, string][] = [['mean', 'Mean'], ['rms', 'RMS'], ['min', 'Min'], ['max', 'Max'], ['pp', 'Peak to peak'],
  ['freq', 'Frequency'], ['duty', 'Duty'], ['rise', 'Rise time'], ['fall', 'Fall time'], ['settle', 'Settling to 1 %']];
export const measOf = signal<'shown' | 'ab'>('shown');
export const measRows = signal<RowId[]>(ROWS.map(r => r[0]));
export const DUTY_DEF = 1e-3;
/** Duty is the share of time the current is above this level. */
export const dutyLevel = signal(DUTY_DEF);

/* ---------- Spectrum ---------- */
export type SpecTo = 50 | 1000 | 200_000;
export const specOf = signal<0 | 1>(0);
export const specTo = signal<SpecTo>(50);
export const specLog = signal(true);
/** Log frequency axis. */
export const specLogF = signal(false);
/** Per root hertz instead of per line. */
export const specDens = signal(false);
/** Window, by its place in specmath.ts WINDOWS. */
export const specWin = signal(0);
/** 0 mean of the blocks, 1 highest, 2 lowest. */
export const specHold = signal(0);
/** Line distance in Hz, 0 when it follows from the data. */
export const specDf = signal(0);

/** A project's settings, or the saved ones at start. A key that is missing goes back to its default. */
export function applyLab(s: Record<string, string>) {
  const m = obj(s, 'pa.math'), r = obj(s, 'pa.measure'), f = obj(s, 'pa.spectrum');
  mathItems.value = Array.isArray(m) ? m.filter((x: any) => x && typeof x.name === 'string' && typeof x.src === 'string').slice(0, MATH_MAX)
    .map((x: any, i: number) => ({ id: i + 1, name: x.name, src: x.src, color: MATH_COLORS.includes(x.color) ? x.color : MATH_COLORS[i], on: x.on !== false })) : MATH_DEF;
  measOf.value = r?.of === 'ab' ? 'ab' : 'shown';
  const rows = Array.isArray(r?.rows) ? ROWS.map(x => x[0]).filter(x => r.rows.includes(x)) : [];
  measRows.value = rows.length ? rows : ROWS.map(x => x[0]);
  dutyLevel.value = r?.duty > 0 ? r.duty : DUTY_DEF;
  specOf.value = f?.of === 1 ? 1 : 0;
  specTo.value = f?.to === 1000 || f?.to === 200_000 ? f.to : 50;
  specLog.value = f?.log !== false; specLogF.value = f?.logf === true; specDens.value = f?.dens === true;
  specWin.value = [1, 2, 3].includes(f?.win) ? f.win : 0; specHold.value = [1, 2].includes(f?.hold) ? f.hold : 0;
  specDf.value = DFS(specTo.value).includes(f?.df) ? f.df : 0;
}
applyLab(saved());
effect(() => {
  const v = [JSON.stringify(mathItems.value.map(({ name, src, color, on }) => ({ name, src, color, on }))),
    JSON.stringify({ of: measOf.value, rows: measRows.value, duty: dutyLevel.value }),
    JSON.stringify({ of: specOf.value, to: specTo.value, log: specLog.value, logf: specLogF.value, dens: specDens.value, win: specWin.value, hold: specHold.value, df: specDf.value })];
  if (automated) return;
  try { KEYS.forEach((k, i) => localStorage.setItem(k, v[i])); } catch { /* session only */ }
});
