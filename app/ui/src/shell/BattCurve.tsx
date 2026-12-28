// The voltage curve of the Battery life panel: which battery, its resistance and cut-off, and what ends the life.
import { batt } from '@/state/sel';
import { types } from '@/state/batts';
import { cfgOf, myBatteries } from '@/state/volt';
import { endSoc, type BattEnd } from '@/state/battend';
import { num } from './format';

const all = () => [...types.value.map(t => ({ id: t.id, c: cfgOf(t) })), ...myBatteries.value.map(c => ({ id: `my:${c.name}`, c }))];

/** The curve in use, null without one, 'lost' when that battery was deleted. */
export function curveNow(): BattEnd | null | 'lost' {
  const b = batt.value;
  if (!b.curve) return null;
  const x = all().find(x => x.id === b.curve);
  return x ? { curve: x.c.curve, cells: num(b.cells), res: num(b.res), cut: num(b.cut) / num(b.cells) } : 'lost';
}
/** Percent kept in the battery by the cut-off at a load, 0 without a curve, NaN when a field is missing. */
export function cutPct(amps: number): number {
  const c = curveNow();
  return c === null ? 0 : c === 'lost' ? NaN : endSoc(c, amps) ?? NaN;
}

export function BattCurve() {
  const b = batt.value, lost = curveNow() === 'lost';
  const set = (p: Partial<typeof b>) => (batt.value = { ...b, ...p });
  const pick = (id: string) => {
    const x = all().find(x => x.id === id);
    if (!x) { set({ curve: '' }); return; }
    set({ curve: id, cells: String(x.c.cells), res: String(x.c.res), cut: String(+(x.c.cut * x.c.cells).toFixed(3)), capacity: String(+(x.c.capAh * 1000).toFixed(3)) });
  };
  const fld = (label: string, k: 'cells' | 'res' | 'cut', u: string) => (
    <div class="frow"><span>{label}</span><span class="fld"><input value={b[k]} aria-label={label} inputMode="decimal" onInput={e => set({ [k]: (e.target as HTMLInputElement).value })} /><u>{u}</u></span></div>);
  return (<>
    <div class="frow"><span>Voltage curve</span><span class="dd sel"><select aria-label="Voltage curve" value={b.curve} onChange={e => pick((e.target as HTMLSelectElement).value)}>
      <option value="">None</option>{lost && <option value={b.curve}>Deleted</option>}{all().map(x => <option key={x.id} value={x.id}>{x.c.name}</option>)}</select></span></div>
    {b.curve && <>{fld('Cells', 'cells', '')}{fld('Cell resistance', 'res', 'Ω')}{fld('Cut-off', 'cut', 'V')}</>}
  </>);
}
/** What ended the estimate. */
export const endText = (r: { byCut: boolean; leftPct: number } | null) => (!r?.byCut ? '' : r.leftPct >= 100 ? 'Below the cut-off from the start' : `Cut-off reached with ${r.leftPct.toFixed(r.leftPct < 10 ? 1 : 0)} % charge left`);
