// The voltage and current controls, the battery and the safe-values card (mockups 57, 62-66): saved values, the open
// windows, and the commands each action sends. Nothing is sent before the user presses Set, Start or a button.
import { signal, computed, effect, type Signal } from '@preact/signals';
import { unit, send, sendAll, ask, askAll, battery, seqLive, has, ext, changed, V_MAX, I_MAX } from './unit';
import { stepsHeld, type StepTop } from './seqheld';
import { link } from './stream';
import { maxOf, overLimit, type LimitKind } from './limits';
import { packCurve, packTooHigh, type BattType } from './battmath';
import { types } from './batts';
import { showToast } from './ui';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function stored<T>(key: string, def: T, ok: (x: unknown) => boolean): Signal<T> {
  let start = def;
  if (!automated && typeof localStorage !== 'undefined') {
    try { const j = JSON.parse(localStorage.getItem(key) ?? 'null'); if (j !== null && ok(j)) start = j; } catch { /* default */ }
  }
  const s = signal<T>(start);
  effect(() => { const v = s.value; if (!automated) { try { localStorage.setItem(key, JSON.stringify(v)); } catch { /* session only */ } } });
  return s;
}

export interface Saved { name: string; v: number }
const savedOk = (x: unknown) => Array.isArray(x) && x.every(p => p && typeof p.name === 'string' && typeof p.v === 'number' && isFinite(p.v));
export const savedV = stored<Saved[]>('pa.presets', [{ name: 'Core', v: 1.8 }, { name: 'Logic', v: 3.3 }, { name: 'USB', v: 5 }, { name: '12 V rail', v: 12 }], savedOk);
export const savedI = stored<Saved[]>('pa.currents', [{ name: 'Sensor', v: 0.01 }, { name: 'MCU', v: 0.1 }, { name: 'USB', v: 0.5 }, { name: 'Full', v: 3 }], savedOk);
export const savedOf = (k: LimitKind) => (k === 'V' ? savedV : savedI);

/** Value texts: volts with 4 decimals, the current limit in mA with 1. */
export const vText = (v: number) => v.toFixed(4);
export const unitOf = (k: LimitKind) => (k === 'V' ? 'V' : 'mA');
export const scaleOf = (k: LimitKind) => (k === 'V' ? 1 : 1000);
export const digitsOf = (k: LimitKind) => (k === 'V' ? 4 : 1);
export const text = (k: LimitKind, v: number) => `${(v * scaleOf(k)).toFixed(digitsOf(k))} ${unitOf(k)}`;
export const topOf = (k: LimitKind) => (k === 'V' ? V_MAX : I_MAX);
export const clampTo = (k: LimitKind, v: number) => Math.min(topOf(k), Math.max(0, +v.toFixed(7)));

/** The current scale is logarithmic from 1 uA to 3 A. */
const LOG_LO = 1e-6, DECADES = Math.log10(I_MAX / LOG_LO);
export const posOf = (k: LimitKind, v: number) => Math.min(1, Math.max(0, k === 'V' ? v / V_MAX : Math.log10(Math.max(v, LOG_LO) / LOG_LO) / DECADES));
/** The value at a place on the scale: 10 mV steps for volts, 3 figures for amps. */
export const valueAt = (k: LimitKind, f: number) => {
  const x = Math.min(1, Math.max(0, f));
  return clampTo(k, k === 'V' ? Math.round(x * V_MAX * 100) / 100 : +(LOG_LO * Math.pow(10, x * DECADES)).toPrecision(3));
};

/** A voltage ends battery mode first: older firmware refuses it in there. */
export const setValue = (k: LimitKind, v: number) => (k === 'V' && battery.peek()?.state && has('BATT')
  ? sendAll(['SOUR:BATT:STAT OFF', `VOLT ${+v.toFixed(6)}`]) : send(`${k === 'V' ? 'VOLT' : 'CURR:LIM'} ${+v.toFixed(6)}`));

/* ---------- windows ---------- */
export type Tab = 'fixed' | 'battery' | 'seq';
export const setWin = signal<{ k: LimitKind; tab: Tab; x: number; y: number; doc?: Document } | null>(null);
/** A value dragged on the bar or the plot, waiting for Set or Cancel. */
export const proposal = signal<{ k: LimitKind; v: number; at: 'bar' | 'plot' } | null>(null);

export function openSet(k: LimitKind, anchor: Element | null, tab?: Tab) {
  if (!link.peek()) return;
  const r = (anchor ?? document.body).getBoundingClientRect();
  proposal.value = null;
  if (setWin.peek()?.k === k && !tab) { setWin.value = null; return; }
  const running = battery.peek()?.state ? 'battery' : seqLive.peek()?.on ? 'seq' : 'fixed';
  setWin.value = { k, tab: tab ?? (k === 'V' ? running : 'fixed'), x: r.left, y: r.bottom + 6, doc: anchor?.ownerDocument };
}
export const closeSet = () => { setWin.value = null; };

/* ---------- battery ---------- */
/** A battery as set up: per cell values, volts and ohms times the cell count go to the unit. */
export interface BattCfg { name: string; type: string; curve: number[]; cells: number; capAh: number; soc: number; res: number; cut: number; speed: 1 | 10 | 100; empty: 'OFF' | 'HOLD' }
export const cfgOf = (t: BattType): BattCfg => ({ name: t.name, type: t.id, curve: t.curve, cells: 1, capAh: t.capAh, soc: 100, res: t.res, cut: t.cut, speed: 1, empty: 'OFF' });
const cfgOk = (x: unknown) => { const c = x as BattCfg; return !!c && Array.isArray(c.curve) && c.curve.length === 21 && c.cells >= 1 && c.capAh > 0; };
/** The first choice, 80 % charged. Zeros until the card's list is read. */
const firstCfg = (t?: BattType): BattCfg => (t ? { ...cfgOf(t), soc: 80 } : { name: 'Battery', type: 'custom', curve: new Array(21).fill(0), cells: 1, capAh: 1, soc: 80, res: 0, cut: 0, speed: 1, empty: 'OFF' });
export const battCfg = stored<BattCfg>('pa.battery', firstCfg(types.peek()[0]), cfgOk);
effect(() => { const t = types.value[0]; if (t && !(battCfg.peek().curve[20] > 0)) battCfg.value = firstCfg(t); });
export const myBatteries = stored<BattCfg[]>('pa.batteries', [], x => Array.isArray(x) && x.every(cfgOk));
/** The battery that is running, for its name and capacity. */
export const running = stored<BattCfg | null>('pa.battery.run', null, cfgOk);

export async function startBattery(c: BattCfg): Promise<boolean> {
  if (packTooHigh(c.curve, c.cells)) { showToast('Pack is over 15 V.', 5000, { kind: 'error' }); return false; }
  const b = battery.peek();
  const ok = await sendAll([
    ...(b?.state ? ['SOUR:BATT:STAT OFF'] : []),
    ...(has('SEQ') && seqLive.peek()?.on ? ['SOUR:SEQ:STAT OFF'] : []),
    `SOUR:BATT:CURV ${packCurve(c.curve, c.cells).join(',')}`,
    `SOUR:BATT:CAP ${+c.capAh.toFixed(9)}`,
    `SOUR:BATT:RES ${+(c.res * c.cells).toFixed(6)}`,
    `SOUR:BATT:CUT ${+(c.cut * c.cells).toFixed(4)}`,
    `SOUR:BATT:SOC ${c.soc}`,
    `SOUR:BATT:SPE ${c.speed}`,
    `SOUR:BATT:EMPT ${c.empty}`,
    'SOUR:BATT:STAT ON',
    'OUTP ON',
  ]);
  if (ok) running.value = c;
  return ok;
}
/** The battery the unit holds: set by this app, another one or its own screen. null: none. It says no name, so the
 *  name and the cells are found by the curve among the ones known here. */
export function unitCfg(a: (string | null)[], known: BattCfg[]): BattCfg | null {
  const [curve, cap, res, cut, speed, empty, soc] = a;
  const pack = (curve ?? '').split(',').map(Number), capAh = Number(cap), ohm = Number(res) || 0, volts = Number(cut) || 0;
  if (pack.length !== 21 || !pack.every(isFinite) || !(pack[20] > 0) || !(capAh > 0)) return null;
  const near = (x: number, y: number) => Math.abs(x - y) <= Math.max(1e-6, Math.abs(y) * 1e-6);
  let first: { k: BattCfg; cells: number } | null = null, found: { k: BattCfg; cells: number } | null = null;
  for (const k of known) {
    const top = k.curve[20], cells = top > 0 ? Math.round(pack[20] / top) : 0;
    if (cells < 1 || cells > 16 || !packCurve(k.curve, cells).every((v, i) => Math.abs(v - pack[i]) < 0.0006)) continue;
    first ??= { k, cells };
    if (near(k.capAh, capAh) && near(k.res * cells, ohm) && Math.abs(k.cut * cells - volts) < 0.0006) { found = { k, cells }; break; }
  }
  const x = found ?? first;
  return {
    name: x?.k.name ?? 'Battery', type: x?.k.type ?? 'custom', curve: x?.k.curve ?? pack, cells: x?.cells ?? 1, capAh,
    soc: Math.min(100, Math.max(0, +Number(soc ?? 100).toFixed(2) || 0)), res: +(ohm / (x?.cells ?? 1)).toFixed(6), cut: +(volts / (x?.cells ?? 1)).toFixed(4),
    speed: ([1, 10, 100] as const).find(s => s === Number(speed)) ?? 1, empty: /^HOLD/i.test(empty ?? '') ? 'HOLD' : 'OFF',
  };
}
const same = (a: BattCfg, b: BattCfg) => a.name === b.name && a.cells === b.cells && a.capAh === b.capAh && Math.abs(a.res - b.res) < 1e-6
  && Math.abs(a.cut - b.cut) < 1e-4 && a.speed === b.speed && a.empty === b.empty && a.curve.every((v, i) => Math.abs(v - b.curve[i]) < 1e-4);

let asking = false, seen: { cfg: BattCfg; on: boolean } | null = null;
/** Reads the unit's battery. A change on the unit's side shows here: the running one, and the next choice. */
export async function readBattery() {
  if (asking) return;
  asking = true;
  const was = battery.peek()?.state;
  const a = await askAll(['SOUR:BATT:CURV?', 'SOUR:BATT:CAP?', 'SOUR:BATT:RES?', 'SOUR:BATT:CUT?', 'SOUR:BATT:SPE?', 'SOUR:BATT:EMPT?', 'SOUR:BATT:SOC?']);
  asking = false;
  const now = battery.peek()?.state;
  if (was !== now) return;
  const on = !!now, c = unitCfg(a, [...(running.peek() ? [running.peek()!] : []), battCfg.peek(), ...myBatteries.peek(), ...types.peek().map(cfgOf)]);
  if (!c) return;
  const run = running.peek();
  if (on && !(run && same(run, c))) running.value = c;
  // The start charge: only one set while off (on the unit or by a command), never what a run left in it.
  const socSet = !on && !!seen && !seen.on && seen.cfg.soc !== c.soc;
  const moved = !seen || !same(seen.cfg, c);
  seen = { cfg: c, on };
  const mine = battCfg.peek();
  if (moved && !same(mine, c)) battCfg.value = { ...c, soc: socSet || (!on && !(mine.curve[20] > 0)) ? c.soc : mine.soc };
  else if (socSet) battCfg.value = { ...mine, soc: c.soc };
}
/** A new link: nothing read yet. */
export const forgetUnitBattery = () => { seen = null; };
// While a battery runs or the window shows it, the unit's screen may change it.
if (typeof window !== 'undefined') setInterval(() => {
  if (!link.peek()) { forgetUnitBattery(); return; }
  if (has('BATT') && (battery.peek()?.state || setWin.peek()?.tab === 'battery')) void readBattery();
}, 1000);
export async function stopBattery() {
  await sendAll(['OUTP OFF', 'SOUR:BATT:STAT OFF']);
}

/* ---------- safe values (screen 57) ---------- */
/** What a pulse at the trigger socket switches on: the unit does it by itself, nothing passes the app. */
export const pulseOn = computed(() => { const a = ext.value['TRIG:PORT'] === 'IN' ? ext.value['TRIG:ACT'] : ''; return a === 'ON' || a === 'SEQ' ? a : null; });
/** The unit starts its steps without the app: on a pulse, or with the output key while they wait for it. */
const stepsWait = computed(() => pulseOn.value === 'SEQ' || !!seqLive.value?.waits);
/** The steps it holds, read while that is so and a device limit is set. Null: not readable. Undefined: not read. */
export const stepTop = signal<StepTop | null | undefined>(undefined);
effect(() => {
  const l = link.value; changed.value;
  if (!l || !stepsWait.value || (maxOf('V') === null && maxOf('I') === null)) { stepTop.value = undefined; return; }
  void stepsHeld(ask).then(t => { if (l === link.peek() && stepsWait.peek()) stepTop.value = t; });
});
export const over = computed(() => {
  const u = unit.value, mv = maxOf('V'), mi = maxOf('I'), t = stepTop.value;
  return { v: u.setV !== null && overLimit(u.setV, mv), i: u.limitA !== null && overLimit(u.limitA, mi),
    steps: t === null || (!!t && (overLimit(t.V, mv) || overLimit(t.I, mi))) };
});
export const isOver = computed(() => !!link.value && (over.value.v || over.value.i || over.value.steps));
/** Never higher than what is set now: the highest saved voltage that fits, else the limit itself. */
export function safeValues(setV: number, limitA: number, maxV: number | null, maxA: number | null, saved: Saved[]) {
  const top = Math.min(setV, maxV ?? setV);
  const fits = saved.map(p => p.v).filter(v => v <= top + 1e-9);
  const v = maxV !== null && setV > maxV && fits.length ? Math.max(...fits) : top;
  return { v, i: Math.min(limitA, maxA ?? limitA) };
}
export const safeCard = signal(false);
export async function useSafeValues() {
  const u = unit.peek(), o = over.peek();
  const s = safeValues(u.setV ?? 0, u.limitA ?? 0, maxOf('V'), maxOf('I'), savedV.peek());
  const ok = await sendAll([
    ...(has('BATT') && battery.peek()?.state ? ['SOUR:BATT:STAT OFF'] : []),
    ...(has('SEQ') && seqLive.peek()?.on ? ['SOUR:SEQ:STAT OFF'] : []),
    ...(o.steps && pulseOn.peek() === 'SEQ' ? ['TRIG:ACT NONE'] : []),
    ...(o.i ? [`CURR:LIM ${+s.i.toFixed(6)}`] : []),
    ...(o.v ? [`VOLT ${+s.v.toFixed(6)}`] : []),
  ]);
  if (ok) safeCard.value = false;
}
/** Output on, from any button or key: with settings above the device limits the card shows instead. */
export function outputOn() {
  if (isOver.peek()) { setWin.value = null; safeCard.value = true; return; }
  void send('OUTP ON');
}
