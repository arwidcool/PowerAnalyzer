// What an agent's call says and when it is refused (screen 76). Pure.
import { scanLine } from './limits.ts';

export type Mode = 'off' | 'read' | 'control';
/** `short` is for the list of calls, the message for the agent. */
export class Refused extends Error { short: string; constructor(text: string, short: string) { super(text); this.name = 'Refused'; this.short = short; } }

const figure = (v: unknown, unit: string) => (typeof v === 'number' && isFinite(v) ? `${+v.toPrecision(6)} ${unit}` : `${JSON.stringify(v) ?? 'nothing'}`.slice(0, 24));
const word = (v: unknown) => String(v ?? '').replace(/[\x00-\x1f\x7f]/g, ' ').slice(0, 48);
const QUANT = ['current', 'voltage', 'power'];
/** One line of the call list: "measure: mean current, 2 s", "compare: a with b". */
export function callText(method: string, p: Record<string, unknown>): string {
  const s = figure(p.seconds ?? 2, 's');
  switch (method) {
    case 'measure': case 'get_window': return `measure: ${QUANT.includes(p.quantity as string) ? `mean ${p.quantity}, ` : ''}${s}`;
    case 'record': case 'capture': return `record: ${s}`;
    case 'compare': return `compare: ${word(p.a)} with ${word(p.b)}`;
    case 'set_voltage': return `set voltage ${figure(p.volts, 'V')}`;
    case 'set_limit': return `set limit ${figure(p.amps, 'A')}`;
    case 'scpi': return `scpi: ${word(p.line)}`;
    case 'status': case 'get_readout': return 'status';
    case 'hello': return 'connected';
    default: return word(method);
  }
}

export interface Gate { control: boolean; viewOnly: boolean; link: boolean; top: number; unit: string }
/** A voltage or limit from an agent: the same bounds as a typed one. Device limits follow in the guarded link. */
export function amount(v: unknown, g: Gate): number {
  if (!g.control) throw new Refused('Read only. The user must set Control in Agent access.', 'read only');
  if (!g.link) throw new Refused('No unit connected.', 'no unit');
  if (g.viewOnly) throw new Refused('View only. Settings cannot change.', 'view only');
  if (typeof v !== 'number' || !isFinite(v)) throw new Refused('Not a number.', 'not a number');
  if (v < 0 || v > g.top) throw new Refused(`Out of range: 0 to ${g.top} ${g.unit}.`, `not 0 to ${g.top} ${g.unit}`);
  return v;
}
/** A raw line from an agent in Control: no value above what the app lets the user type. */
export function rawLine(line: string, topV: number, topI: number) {
  for (const x of scanLine(line).sets) {
    const top = x.k === 'V' ? topV : topI, u = x.k === 'V' ? 'V' : 'A';
    if (x.v === null || !isFinite(x.v)) throw new Refused('Unreadable value.', 'unreadable value');
    if (x.v < 0 || x.v > top) throw new Refused(`Out of range: 0 to ${top} ${u}.`, `not 0 to ${top} ${u}`);
  }
}

/** The recording an agent names. The names it could have meant are in the refusal. */
export function byName<T extends { name: string }>(list: T[], name: unknown): T {
  const hit = list.filter(x => x.name === name);
  if (hit.length > 1) throw new Refused('Two open recordings have this name. Rename one.', 'two with this name');
  if (!hit.length) throw new Refused(list.length ? `Not open. Open now: ${list.slice(0, 20).map(x => x.name).join(', ')}.` : 'No recording is open.', 'not open');
  return hit[0];
}
/** Change of a against b in percent, null when it cannot be said. */
export const change = (a: number | null, b: number | null) => (a === null || b === null || b === 0 || !isFinite(a) || !isFinite(b) ? null : +(((a - b) / Math.abs(b)) * 100).toPrecision(4));

/** The mode kept for the next start. Control is never kept. */
export const startMode = (saved: string | null): Mode => (saved === '1' ? 'read' : 'off');
export interface Call { t: string; text: string; bad: boolean }
export const addCall = (l: Call[], c: Call) => [c, ...l].slice(0, 50);
