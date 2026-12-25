// Calibrate current: SENS:CURR:CAL. The unit measures what it reads with no current, relay open and closed, at voltages
// up to 15 V, and saves it. CURR:CAL:STAT? answers state, percent, seconds left, part, then what LOW, MID and HIGH were
// off by before (A), the current it found at the output (A), and seconds since the unit started.
export type CurCalState = 'idle' | 'run' | 'done' | 'load' | 'stopped';
export interface CurCal { state: CurCalState; pct: number; left: number; part: number; off: [number, number, number]; load: number; up: number }

const STATES: CurCalState[] = ['idle', 'run', 'done', 'load', 'stopped'];
/** The unit is warm after this long, s. */
export const WARM_S = 20 * 60;

export function parseCurCal(a: string | null | undefined): CurCal | null {
  const v = (a ?? '').split(',').map(Number);
  if (v.length < 9 || v.some(x => !isFinite(x)) || !STATES[v[0]]) return null;
  return { state: STATES[v[0]], pct: Math.min(100, Math.max(0, v[1])), left: v[2], part: v[3], off: [v[4], v[5], v[6]], load: v[7], up: v[8] };
}

/** 45 s, 4 min, 1 h 12 min. */
export function spanText(s: number): string {
  if (s < 60) return `${Math.max(0, Math.round(s))} s`;
  const m = Math.floor(s / 60);
  return m < 60 ? `${m} min` : m % 60 ? `${Math.floor(m / 60)} h ${m % 60} min` : `${Math.floor(m / 60)} h`;
}
/** Time left: never "0 min" before the end. */
export const leftText = (s: number) => (s < 60 ? 'Under a minute left' : `About ${Math.ceil(s / 60)} min left`);
