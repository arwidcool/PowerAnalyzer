// Battery emulation maths (pure, tests/volt.test.mjs). Curves are one cell, volts at 0, 5 ... 100 % charge.
// A pack is cells in series: volts and ohms times the cell count, capacity unchanged.
// The built-in types and their curves are in batttypes.ts.

export const POINTS = 21;
export const MAX_PACK_V = 15;

export type XY = [number, number];
const interp = (p: XY[], x: number) => {
  if (x <= p[0][0]) return p[0][1];
  for (let i = 1; i < p.length; i++) if (x <= p[i][0]) return p[i - 1][1] + ((x - p[i - 1][0]) / (p[i][0] - p[i - 1][0])) * (p[i][1] - p[i - 1][1]);
  return p[p.length - 1][1];
};
export const grid = (f: (soc: number) => number) => Array.from({ length: POINTS }, (_, i) => Math.round(f(i * 5) * 1000) / 1000);
/** Points of [charge %, volts], rising in charge. */
export const fromSoc = (p: XY[]) => grid(s => interp(p, s));
/** Points of [charge taken out, volts] from a discharge graph; the last point is empty. */
export const fromDrawn = (p: XY[]) => { const end = p[p.length - 1][0]; return grid(s => interp(p, end * (1 - s / 100))); };

export interface BattType {
  id: string; name: string;
  /** One cell: the curve and the defaults (Ah, ohm, volt). */
  curve: number[]; capAh: number; res: number; cut: number;
}

export const rangeText = (curve: number[]) => `${Math.min(...curve).toFixed(1)} to ${Math.max(...curve).toFixed(1)} V`;

/** No-load volts of a curve at a charge in %. */
/** "NMC (NCM)" in a heading is "NMC". */
export const shortName = (n: string) => n.replace(/ \(.*\)$/, '');
export function ocvAt(curve: number[], soc: number): number {
  const x = (Math.min(100, Math.max(0, soc)) / 100) * (curve.length - 1), i = Math.min(curve.length - 2, Math.floor(x));
  return curve[i] + (x - i) * (curve[i + 1] - curve[i]);
}
export const packCurve = (cell: number[], cells: number) => cell.map(v => Math.round(v * cells * 10000) / 10000);
export const packTooHigh = (cell: number[], cells: number) => Math.max(...cell) * cells > MAX_PACK_V + 1e-9;

/** One time step: the charge a current takes out, sped up by the drain speed. */
export function drain(soc: number, usedAh: number, amps: number, dt: number, capAh: number, speed: number) {
  const ah = (Math.max(0, amps) * dt * speed) / 3600;
  return { soc: Math.max(0, soc - (ah / capAh) * 100), usedAh: usedAh + ah };
}
/** Empty: no charge left, or the voltage under load below the cut-off. */
export const isEmpty = (soc: number, volts: number, cut: number) => soc <= 0 || volts < cut;
/** Hours left at a mean current, or null with no current. */
export const runtimeH = (soc: number, capAh: number, amps: number, speed = 1) => (amps > 0 ? ((soc / 100) * capAh) / (amps * speed) : null);

/** A curve file: "charge %, volts" per line, header allowed. Returns 21 points or why not. */
export function parseCurveCsv(text: string): { curve: number[] } | { error: string } {
  const pts: XY[] = [];
  const lines = text.replace(/^﻿/, '').split(/\r?\n/);
  for (let n = 0; n < lines.length; n++) {
    const line = lines[n].trim();
    if (!line || line[0] === '#') continue;
    const parts = /[;\t]/.test(line) ? line.split(/[;\t]/).map(s => s.trim().replace(',', '.')) : line.split(',').map(s => s.trim());
    const nums = parts.filter(s => s !== '').map(s => Number(s.replace(/\s*[%V]$/i, '')));
    if (nums.length === 2 && nums.every(isFinite)) pts.push([nums[0], nums[1]]);
    else if (pts.length || nums.some(isFinite)) return { error: `Line ${n + 1} is not "charge, volts".` };
  }
  if (pts.length < 2) return { error: 'No curve points found.' };
  pts.sort((a, b) => a[0] - b[0]);
  for (let i = 0; i < pts.length; i++) {
    const [soc, v] = pts[i];
    if (soc < 0 || soc > 100) return { error: 'Charge must be 0 to 100 %.' };
    if (v <= 0) return { error: 'Volts must be above 0.' };
    if (i && soc === pts[i - 1][0]) return { error: `Charge ${soc} % is there twice.` };
    if (i && v < pts[i - 1][1]) return { error: 'Volts must rise with charge.' };
  }
  if (pts[0][0] !== 0 || pts[pts.length - 1][0] !== 100) return { error: 'The curve must cover 0 to 100 %.' };
  return { curve: fromSoc(pts) };
}

/** The Active and Sleep fields are open: with no pulses to work from, or once something is typed there. */
export const manualOpen = (pulses: boolean, activeA: string, sleepA: string) => !pulses || !!activeA.trim() || !!sleepA.trim();
