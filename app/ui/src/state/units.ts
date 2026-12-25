// Display units and number settings (mockup screen 52, Settings > Display). Saved in localStorage "pa.disp".
//
// For other panels (Selections table, Monitor, Log): read `unitsAh` from '@/state/sel' (true = Ah and Wh, false = C and J;
// it is saved there with the other selection settings and the Settings > Display toggle writes it). Format charge and
// energy with `chargeParts(q, ah, d)` / `energyParts(e, ah, d)` from this file, `d` = `sigFigs.value`.
// `statScope` says what the Statistics panel shows with no selection: 'whole' record held, or 'view' (the shown window).
// `clickClears` says whether a plain click on the plot clears the selection.
import { signal, effect } from '@preact/signals';
import { engParts, partsIn, rangeParts } from '@/shell/format';
import { chargeIn, energyIn } from './unitconv';

const KEY = 'pa.disp';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function load(): Record<string, unknown> {
  if (automated || typeof localStorage === 'undefined') return {};
  try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; }
}
const s0 = load();

export const SIG_MIN = 2, SIG_MAX = 6, SIG_DEFAULT = 4;
export const clampSig = (n: number) => Math.min(SIG_MAX, Math.max(SIG_MIN, Math.round(n)));
export const sigFigs = signal<number>(typeof s0.sig === 'number' ? clampSig(s0.sig) : SIG_DEFAULT);
export type StatScope = 'whole' | 'view';
export const statScope = signal<StatScope>(s0.scope === 'view' ? 'view' : 'whole');
export const clickClears = signal<boolean>(s0.clickClears !== false);

/** The unit of the current, voltage and power readings. Empty: the one that fits best. */
export const UNITS = { A: ['A', 'mA', 'µA', 'nA'], V: ['V', 'mV', 'µV'], W: ['W', 'mW', 'µW'] } as const;
export type Quantity = keyof typeof UNITS;
const unit0 = (q: Quantity) => { const u = (s0.unit as Record<string, unknown> | undefined)?.[q]; return (UNITS[q] as readonly string[]).includes(u as string) ? u as string : ''; };
export const fixedUnit = signal<Record<Quantity, string>>({ A: unit0('A'), V: unit0('V'), W: unit0('W') });
export const setFixedUnit = (q: Quantity, u: string) => { fixedUnit.value = { ...fixedUnit.value, [q]: u }; };
/** A reading as [number, unit]. `secs`: a mean over that time, which says where the digits of a current end. `range`: the
 *  finest one it was measured in, -1 not known (shell/format.ts rangeParts). */
/** LOW shows 1 nA in a mean of 1 s and more (owner 12-22), else what the unit's display shows. */
export const readParts = (v: number, q: Quantity, d = 4, secs?: number, range = -1) => rangeParts(v, q, range === 0 && (secs ?? 0) >= 0.999 ? -1 : range, fixedUnit.value[q]) ?? partsIn(v, q, fixedUnit.value[q], d, secs);
export const readText = (v: number, q: Quantity, d = 4, secs?: number, range = -1) => readParts(v, q, d, secs, range).join(' ').trim();
/** Style of a large figure: more digits than its place was made for are set smaller, never cut. */
export const figFit = (n: string, d: number) => (n.replace('-', '').length > d + 1 ? `font-size:${((d + 1) / n.length).toFixed(3)}em` : `min-width:${d + 0.35}ch`);

/** Charge in coulomb as [number, unit]: C, or Ah when `ah`. */
export const chargeParts = (q: number, ah: boolean, d = SIG_DEFAULT): [string, string] => { const [v, u] = chargeIn(q, ah); return engParts(v, u, d); };
/** Energy in joule as [number, unit]: J, or Wh when `ah`. */
export const energyParts = (e: number, ah: boolean, d = SIG_DEFAULT): [string, string] => { const [v, u] = energyIn(e, ah); return engParts(v, u, d); };
/** The same as one string, "2.183 µAh". */
export const chargeText = (q: number, ah: boolean, d = SIG_DEFAULT) => { const [n, u] = chargeParts(q, ah, d); return u ? `${n} ${u}` : n; };
export const energyText = (e: number, ah: boolean, d = SIG_DEFAULT) => { const [n, u] = energyParts(e, ah, d); return u ? `${n} ${u}` : n; };

effect(() => {
  if (automated) return;
  try { localStorage.setItem(KEY, JSON.stringify({ ...load(), sig: sigFigs.value, scope: statScope.value, clickClears: clickClears.value, unit: fixedUnit.value })); } catch { /* session only */ }
});
