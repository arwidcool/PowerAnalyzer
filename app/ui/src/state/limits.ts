// Device under test (mockup screen 47): saved profiles with a name, a max voltage and a max current. The active
// profile caps the set voltage and the current limit: a higher value is refused with a toast. Saved in localStorage
// "pa.limits". A blank max is no limit. Pure helpers (`overLimit`, `limitText`) have no browser state, for the tests.
import { signal, computed, effect } from '@preact/signals';
import { parseLine, parseNum, parseBool, argList } from './scpi.ts';

export interface Profile { id: number; name: string; maxV: number | null; maxA: number | null }
export type LimitKind = 'V' | 'I';

const KEY = 'pa.limits';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function load(): { list: Profile[]; active: number | null } {
  if (automated || typeof localStorage === 'undefined') return { list: [], active: null };
  try {
    const o = JSON.parse(localStorage.getItem(KEY) || '{}');
    const ok = (x: unknown): x is number | null => x === null || (typeof x === 'number' && isFinite(x) && x > 0);
    const list = (Array.isArray(o.list) ? o.list : []).filter((p: Profile) => p && typeof p.id === 'number' && typeof p.name === 'string' && ok(p.maxV) && ok(p.maxA));
    return { list, active: list.some((p: Profile) => p.id === o.active) ? o.active : null };
  } catch { return { list: [], active: null }; }
}
const s0 = load();
export const profiles = signal<Profile[]>(s0.list);
export const activeId = signal<number | null>(s0.active);
export const activeProfile = computed(() => profiles.value.find(p => p.id === activeId.value) ?? null);
let seq = s0.list.reduce((m, p) => Math.max(m, p.id), 0) + 1;

/** The max of a kind in the active profile, or null for none. */
export const maxOf = (k: LimitKind): number | null => { const p = activeProfile.value; return p ? (k === 'V' ? p.maxV : p.maxA) : null; };

/** Value above the max (a tiny margin keeps 3.6 V equal to 3.6 V). */
export const overLimit = (value: number, max: number | null) => max !== null && value > max * (1 + 1e-9) + 1e-12;
/** "5.000 V" or "500.0 mA": volts with 3 decimals, current in mA with 1. */
export const limitText = (k: LimitKind, v: number) => (k === 'V' ? `${v.toFixed(3)} V` : `${(v * 1000).toFixed(1)} mA`);
/** The toast text for a refused value. */
export const limitMessage = (k: LimitKind, value: number, max: number) => `${limitText(k, value)} is above this device's ${limitText(k, max)} limit.`;

/** Set by shell/Limits.tsx: bring the field of this kind into view. */
export const limitHook: { change: (k: LimitKind) => void } = { change: () => undefined };

export function addProfile(name?: string): Profile {
  const p: Profile = { id: seq++, name: name ?? `Device ${profiles.peek().length + 1}`, maxV: null, maxA: null };
  profiles.value = [...profiles.peek(), p]; activeId.value = p.id;
  return p;
}
export function editProfile(patch: Partial<Omit<Profile, 'id'>>) {
  const p = activeProfile.peek() ?? addProfile();
  profiles.value = profiles.peek().map(x => (x.id === p.id ? { ...x, ...patch } : x));
}
export function removeProfile(id: number) {
  profiles.value = profiles.peek().filter(p => p.id !== id);
  if (activeId.peek() === id) activeId.value = null;
}

/** What one line would set, as the unit reads it (state/scpi.ts). */
export interface Scan {
  /** Voltages and limits the line sets; null is a value the app cannot read. */
  sets: { k: LimitKind; v: number | null; step: boolean }[];
  /** Output, battery or sequence switched on, with what the line set before it. */
  on: { what: 'out' | 'batt' | 'seq'; v: boolean; i: boolean }[];
  /** A command that can set values the app cannot see. */
  unchecked: string | null;
  seqClear: boolean;
}
export function scanLine(line: string): Scan {
  const r: Scan = { sets: [], on: [], unchecked: null, seqClear: false };
  let v = false, i = false;
  const set = (k: LimitKind, x: number | null, step = false) => { r.sets.push({ k, v: x, step }); if (k === 'V') v = true; else i = true; };
  for (const c of parseLine(line)) {
    if (c.query) continue;
    const has = (key: string) => c.keys.includes(key);
    const a = argList(c.args);
    const on = () => a.length === 1 && parseBool(a[0]) !== false;
    // CAL:POIN without a meter value may set the output to a value the unit picks. Calibrate current and the guided calibration go up to 15 V.
    if (has('APPL') || has('*RCL') || has('CURR:CAL') || has('CAL:GUID:STAR') || has('CAL:GUID:NEXT') || (has('CAL:POIN') && a.length < 3)) r.unchecked = c.header.toUpperCase();
    if (has('VOLT')) set('V', a.length === 1 ? parseNum(a[0], 0, 15.2) : null);
    if (has('CURR')) set('I', a.length === 1 ? parseNum(a[0], 0, 3.3) : null);
    if (has('SOUR:BATT:CURV')) for (const x of a.length ? a : ['']) set('V', parseNum(x, 0, 15.2));
    if (has('SOUR:SEQ:ADD')) { set('V', parseNum(a[1] ?? '', 0, 15.2), true); set('I', parseNum(a[2] ?? '', 0, 3.3), true); }
    if (has('SOUR:SEQ:CLE')) r.seqClear = true;
    if (has('OUTP') && on()) r.on.push({ what: 'out', v, i });
    // A pulse on the trigger port then does it, with nobody there to check.
    if (has('TRIG:ACT') && a.length === 1 && /^(ON|SEQ(UENCE)?)$/i.test(a[0])) r.on.push({ what: /^ON$/i.test(a[0]) ? 'out' : 'seq', v, i });
    if (has('SOUR:BATT:STAT') && a.length === 1 && /^(ON|1)$/i.test(a[0])) r.on.push({ what: 'batt', v, i });
    if (has('SOUR:SEQ:STAT') && on()) r.on.push({ what: 'seq', v, i });
  }
  return r;
}

export interface Refusal { k: LimitKind; text: string }
/** A line refused by a device limit: thrown by every link (link/guard.ts). */
export class LimitError extends Error {
  k: LimitKind;
  constructor(r: Refusal) { super(r.text); this.name = 'LimitError'; this.k = r.k; }
}
/** Null when a value is within the active profile. */
export function checkValue(k: LimitKind, value: number): Refusal | null {
  const max = maxOf(k);
  return max !== null && overLimit(value, max) ? { k, text: limitMessage(k, value, max) } : null;
}
/** The values in the line against the active profile. */
export function checkScan(s: Scan): Refusal | null {
  const vm = maxOf('V') !== null, im = maxOf('I') !== null;
  if (s.unchecked && (vm || im)) return { k: vm ? 'V' : 'I', text: `${s.unchecked} is not allowed with a device limit.` };
  for (const x of s.sets) {
    if (maxOf(x.k) === null) continue;
    if (x.v === null) return { k: x.k, text: 'Unreadable value. Refused by the device limit.' };
    const o = checkValue(x.k, x.v); if (o) return o;
  }
  return null;
}

/** The first voltage or current limit a line sets, or null. */
export function limitCmd(cmd: string): { k: LimitKind; v: number } | null {
  const x = scanLine(cmd).sets[0];
  return x && x.v !== null ? { k: x.k, v: x.v } : null;
}
/** Null when the values in the line may go, else the refusal. */
export const refuseText = (line: string): Refusal | null => checkScan(scanLine(line));

effect(() => {
  if (automated) return;
  try { localStorage.setItem(KEY, JSON.stringify({ list: profiles.value, active: activeId.value })); } catch { /* session only */ }
});
