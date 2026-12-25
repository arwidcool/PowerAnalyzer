// What a dropped file is (screen 75). Pure: name and first text in, kind out.
export type DropKind = 'recording' | 'project' | 'csv' | null;
export function kindOfName(name: string): DropKind {
  const x = /\.([a-z0-9]+)$/i.exec(name)?.[1].toLowerCase();
  return x === 'pacap' ? 'recording' : x === 'paproj' ? 'project' : x === 'csv' ? 'csv' : null;
}
/** The two CSV files the app reads: sequence steps start with the head line "Shape", battery curves with numbers. */
export const isSequenceCsv = (text: string) => /^\uFEFF?(#[^\n]*\n)*\s*"?shape"?\s*[,;]/i.test(text);
/** Time and voltage: a head line that starts with the time. */
export const isTimeCsv = (text: string) => /^\uFEFF?(#[^\n]*\n)*\s*"?(time|t)(?![a-z])[^,;\t\n]*[,;\t]/i.test(text);
export interface Sorted<F> { projects: F[]; recordings: F[]; csv: F[]; other: F[] }
export function sortFiles<F extends { name: string }>(files: F[]): Sorted<F> {
  const s: Sorted<F> = { projects: [], recordings: [], csv: [], other: [] };
  for (const f of files) { const k = kindOfName(f.name); (k === 'project' ? s.projects : k === 'recording' ? s.recordings : k === 'csv' ? s.csv : s.other).push(f); }
  return s;
}
const short = (n: string) => (n.length > 34 ? `${n.slice(0, 30)}...` : n);
/** "notes.txt not opened. Drop .pacap, .paproj or .csv files." */
export const refusal = (names: string[]) => `${names.length === 1 ? short(names[0]) : `${names.length} files`} not opened. Drop .pacap, .paproj or .csv files.`;
export const countText = (n: number) => (n > 1 ? `${n} files` : n === 1 ? '1 file' : '');
