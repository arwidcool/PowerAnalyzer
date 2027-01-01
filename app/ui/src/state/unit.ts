// What the unit reports about itself, read over SCPI (firmware src/net/Scpi.cpp command table).
// Read on connect, after every change the user makes and twice a second, so a trip or a change at the front panel shows
// at once. The app never sends a setting the user did not ask for, and never turns the output on by itself.
import { Joined } from './joined';
import { DISTURBED, DISTURBED_TEXT, LIMIT_OFF, faultName, faultSaid, refusalWords } from './faultwords';
import { noteNotice } from './notices';
import { signal, computed, effect } from '@preact/signals';
import { link, nowS, liveRows, addEvent, setCounting } from './stream';
import { faultMoment, limitMoment, LOOK_BACK, type Moment } from './faultmoment';
import { showToast } from './ui';
import { LimitError, limitHook } from './limits';
import { drivenElsewhere, DRIVEN, viewOnly } from './viewonly';
import { parseFaultLog, supplyNow, parseLimits, parseLoss, lossStep, lossList, type LossRun, type Supply } from './unitinfo';
import { eng } from '@/shell/format';
import { outLog } from './outlog';

export interface UnitState {
  model: string; serial: string; firmware: string; address: string;
  setV: number | null; limitA: number | null; ovp: number | null;
  output: boolean | null; sense: boolean | null; discharge: boolean | null; rangeAuto: boolean | null;
  faults: string | null;
}

const EMPTY: UnitState = {
  model: '', serial: '', firmware: '', address: '', setV: null, limitA: null, ovp: null,
  output: null, sense: null, discharge: null, rangeAuto: null, faults: null,
};
export const unit = signal<UnitState>(EMPTY);
/** The unit's output: 0 to 15 V, 3 A, source only. */
export const V_MAX = 15, I_MAX = 3;
export const lastError = signal<string | null>(null);

export interface Fault { code: number; name: string }
/** SYST:FAUL? answers `33,"Over-voltage",35,"Current limit trip"` or `0,"No fault"`. */
export function parseFaults(s: string | null): Fault[] {
  if (!s) return [];
  const out: Fault[] = [], re = /(\d+)\s*,\s*"([^"]*)"/g;
  let m: RegExpExecArray | null;
  while ((m = re.exec(s))) if (+m[1] !== 0) out.push({ code: +m[1], name: faultName(+m[1], m[2]) });
  if (!out.length && /^\s*[1-9]\d*\s*$/.test(s)) out.push({ code: +s.trim(), name: `Fault ${s.trim()}` });
  return out;
}
export const faultList = computed(() => parseFaults(unit.value.faults));
/** The faults that keep the output off. The disturbed state does not. */
export const trips = computed(() => faultList.value.filter(f => f.code !== DISTURBED));
/** Why something waits for the faults. */
export const faultWhy = () => (trips.value.length ? 'Clear the fault first.' : DISTURBED_TEXT.join(' '));
/** Readings during a live fault are left out of the totals. */
export const faultLive = computed(() => !!link.value && faultList.value.length > 0);
effect(() => setCounting(!faultLive.value));
/** Every fault seen this session, with the time it was first seen and cleared. */
export interface FaultSeen { code: number; name: string; at: number; cleared: number | null;
  /** When the output was cut in the samples, null when they do not show it. Times count from the start of `link`. */
  cut: Moment | null; link: unknown; /** The output was off when it was seen. */ off: boolean }
export const faultLog = signal<FaultSeen[]>([]);
/** The highest sample around the trip, for a voltage or a current fault. */
export const faultValue = (f: FaultSeen) => (!f.cut ? null : /volt/i.test(f.name) ? { v: f.cut.volts, u: 'V' } : /current|short|limit/i.test(f.name) ? { v: f.cut.amps, u: 'A' } : null);

const num = (s: string | null) => { if (s === null) return null; const v = parseFloat(s); return isFinite(v) ? v : null; };
const bool = (s: string | null) => (s === null ? null : /^(1|ON)$/i.test(s.trim()));
const unq = (s: string | null) => (s ?? '').replace(/^"|"$/g, '');

export async function ask(q: string): Promise<string | null> {
  const l = link.value; if (!l) return null;
  try { return await l.scpi(q); } catch { return null; }
}

/** The answers of several questions, a few to a line: the unit has one line to read instead of six. */
const joined = new WeakMap<object, Joined>();
export async function askAll(qs: string[]): Promise<(string | null)[]> {
  const l = link.value; if (!l) return qs.map(() => null);
  let j = joined.get(l); if (!j) joined.set(l, j = new Joined());
  return j.ask(qs, ask);
}

function noteFaults(s: string | null, on: boolean | null) {
  const now = parseFaults(s), log = faultLog.peek(), t = Date.now();
  let next = log.map(f => (f.cleared === null && !now.some(n => n.code === f.code) ? { ...f, cleared: t } : f));
  for (const f of now) if (!next.some(x => x.code === f.code && x.cleared === null)) {
    if (f.code === DISTURBED) {   // the output stays as it is, the banner says what to do
      next = [...next, { ...f, at: t, cleared: null, cut: null, link: link.peek(), off: on !== true }];
      addEvent(f.name, true, nowS(), 'fault'); noteNotice(DISTURBED_TEXT.join(' '), 'error');
      continue;
    }
    const end = nowS(), rows = liveRows(end - LOOK_BACK, end), cut = rows ? (f.code === LIMIT_OFF ? limitMoment : faultMoment)(rows) : null;
    next = [...next, { ...f, at: t, cleared: null, cut, link: link.peek(), off: on !== true }];
    const said = faultSaid(f.code, f.name, on !== true);
    addEvent(said, true, cut?.t ?? end, 'fault');
    showToast(`${said}. Output is ${on ? 'on' : 'off'}.`, 6000, { kind: 'error', detail: 'Faults tab.' });
  }
  if (next !== log) faultLog.value = next;
  if (s !== null && s !== pastFor) { pastFor = s; void readPast(); }
  if (next.some(f => f.at === t && !f.cut && f.code !== DISTURBED)) setTimeout(() => lateCut(t), 1500);
}
/** Without a load the output takes a while to fall: look once more. */
function lateCut(at: number) {
  const l = link.peek(), end = nowS(), rows = liveRows(end - LOOK_BACK - 1.5, end); if (!rows) return;
  faultLog.value = faultLog.peek().map(f => (f.at === at && f.link === l && !f.cut && f.code !== DISTURBED ? { ...f, cut: (f.code === LIMIT_OFF ? limitMoment : faultMoment)(rows) } : f));
}

/** The faults the unit itself keeps (SYST:FAUL:LOG?), newest first. `at` null: before its last restart. Null: not read. */
export interface PastFaultAt { code: number; name: string; at: number | null; value: number }
export const pastFaults = signal<PastFaultAt[] | null>(null);
/** The fault answer the history was read for: read again when it changes. */
let pastFor: string | null = null;
async function readPast() {
  if (!caps.peek().has('FAULTLOG')) return;
  const l = link.peek(), a = await ask('SYST:FAUL:LOG?'), now = Date.now();
  if (a !== null && l === link.peek()) pastFaults.value = parseFaultLog(a).map(({ ago, ...f }) => ({ ...f, name: faultName(f.code, f.name), at: ago === null ? null : now - ago * 1000 }));
}

/** SYST:COMM:DRIV? answers 2: another client drives the unit. */
export const driverOther = signal(false);
/** The user took control: only where the unit takes settings from two clients. */
const taken = signal(false);
effect(() => { drivenElsewhere.value = driverOther.value && !taken.value && !viewOnly.value; });
export const canTake = computed(() => !!link.value?.takes);
export function takeControl() { if (canTake.peek()) taken.value = true; }
/** Why nothing can be set now, or undefined. Values stay shown. */
export const locked = computed(() => (!link.value ? 'No instrument.' : drivenElsewhere.value ? DRIVEN : undefined));

/** How often and how long the output was limited since the connection (OUTP:MODE:EVEN?). Null: not read. */
export const limitCount = signal<{ n: number; s: number } | null>(null);
/** Limits not in the event list yet, and when the last line went in: a line every 5 s at most. */
let limNew = 0, limAt = 0;
function useLimits(said: string | null) {
  const v = parseLimits(said); if (!v) return;
  const c = limitCount.peek();
  // The first answer counts from before the connection.
  if (!c) { limitCount.value = { n: 0, s: 0 }; return; }
  if (v.n || v.s) limitCount.value = { n: c.n + v.n, s: c.s + v.s };
  limNew += v.n;
  if (!limNew || Date.now() - limAt < 5000) return;
  const a = unit.peek().limitA;
  addEvent(`Limit reached${limNew > 1 ? ` ${limNew} times` : ''}${a === null ? '' : `, ${eng(a, 'A', 3)}`}`, true, nowS(), 'output');
  limNew = 0; limAt = Date.now();
}

/** Why samples were lost since the connection (SYST:STR?), the largest first. Null: the unit does not say. */
export const losses = signal<{ why: string; n: number }[] | null>(null);
let lossRun: LossRun | null = null, tells = false, lossAt = 0;
function useLosses(a: string | null) {
  const v = parseLoss(a); if (!v) return;
  lossRun = lossStep(lossRun, v);
  const n = lossList(lossRun);
  if (!losses.peek() || JSON.stringify(n) !== JSON.stringify(losses.peek())) losses.value = n;
}

/** Text on a control whose command the unit does not know. */
export const NEED_FW = 'Update the firmware.';
/** The command groups the unit has, from SYST:CAP?. Older firmware answers -113 and has none. */
export const caps = signal<ReadonlySet<string>>(new Set<string>());
export const has = (g: string) => caps.value.has(g);
/** Why a control of this group is greyed, or undefined when it works. */
export const why = (g: string): string | undefined => (!link.value ? 'No instrument.' : has(g) ? undefined : NEED_FW);

/** Why a setting of this group cannot be made now, or undefined. */
export const noSet = (g?: string): string | undefined => locked.value ?? (g ? why(g) : undefined);

/** Why the output button is greyed for another client, or undefined. Off always works where the unit takes it. */
export const outLock = (): string | undefined => (link.value && !(unit.value.output && canTake.value) ? locked.value : undefined);

/** The settings of the groups, as answered, keyed by the query without '?'. */
export const ext = signal<Record<string, string>>({});
const EXT: Record<string, string[]> = {
  RELAY: ['OUTP:REL', 'OUTP:DISC:AUTO', 'OUTP:DISC:TIME'],
  CHARGE1: ['OUTP:REL:CHAR'],
  PROT: ['CURR:PROT', 'CURR:PROT:DEL', 'OUTP:PROT:SHOR', 'POW:LIM', 'VOLT:MAX', 'CURR:MAX'],
  ARANGE: ['CURR:RANG:LOW', 'CURR:RANG:MID', 'CURR:RANG:TIME'],
  HIDE: ['CURR:HIDE'],
  ATLIMIT: ['CURR:LIM:MODE', 'CURR:LIM:DEL'],
  PANEL: ['SYST:PAN:BRIG', 'SYST:PAN:STAR'],
  CLOCK: ['SYST:TIME', 'SYST:DATE'],
  CARD: ['MMEM:CARD', 'MMEM:LOG', 'MMEM:LOG:INT'],
  LAN: ['SYST:COMM:LAN:DHCP', 'SYST:COMM:LAN:MASK', 'SYST:COMM:LAN:LINK'],
  USBNET: ['SYST:COMM:USB:LINK'],
  TRIG: ['TRIG:PORT', 'TRIG:EDGE', 'TRIG:PULS'],
  TRIGIN: ['TRIG:ACT', 'TRIG:WHEN'],
  LOGIC: ['DIG:ENAB', 'DIG:STAT'],
  CAL: ['CAL:STAT'],
  SUPPLY: ['SYST:POW:SOUR'],
  STARTZERO: ['CURR:ZERO:AUTO'],
};

/** A battery as the unit reports it (SOUR:BATT?). */
export interface BattLive { state: number; soc: number; usedAh: number; noLoad: number; set: number; drop: number }
export const battery = signal<BattLive | null>(null);
export const seqLive = signal<{ on: boolean; waits: boolean; step: number; repeat: number; seconds: number } | null>(null);
export const outMode = signal<'CV' | 'CC' | 'OFF' | null>(null);
/** Folded back now (CURR:LIM:STAT?). */
export const folded = signal(false);
/** Largest voltage drop of the last answers (the unit reports the largest since the query before). */
let drops: number[] = [];
export const peakDrop = signal(0);

/** Counts the changes of the unit's settings seen, by whoever made them. */
export const changed = signal(0);
let capsOf: unknown = null;
/** Queries newer firmware answers: a count of settings changes, and the sweep started at the front panel. */
let counts = false, sweeps = false, lastCount = '', idle = 0;
/** The answer to a question the unit may not know. *OPC? always answers, so old firmware's -113 cannot leave the line
 *  without one, and SYST:ERR? takes that error away. Questions only: a page that does not drive may send no more.
 *  '' : not known. Null: no answer at all. */
const probe = async (q: string) => { const a = await ask(`${q};*OPC?;SYST:ERR?`); return a === null ? null : /^(.*?);1;-?\d+,/.exec(a)?.[1] ?? ''; };
const answers = async (q: string) => (await probe(q)) || null;
async function probeCaps() {
  const l = link.peek();
  if (!l || capsOf === l) return;
  const a = await probe('SYST:CAP?');
  if (a === null) return;
  capsOf = l;
  ext.value = {}; supply.value = null; battery.value = null; seqLive.value = null; outMode.value = null; folded.value = false; drops = []; peakDrop.value = 0;
  counts = false; sweeps = false; lastCount = ''; idle = 0;
  pastFaults.value = null; pastFor = null; driverOther.value = false; taken.value = false; limitCount.value = null; limNew = limAt = 0;
  losses.value = null; lossRun = null; tells = false; lossAt = 0;
  caps.value = new Set(a.replace(/"/g, '').split(',').map(x => x.trim().toUpperCase()).filter(Boolean));
  counts = (await answers('SYST:SETT:COUN?')) !== null;
  // Newer than the groups of SYST:CAP?: there when it answers.
  if ((await answers('CURR:HIDE?')) !== null) caps.value = new Set([...caps.value, 'HIDE']);
  if ((await answers('SYST:REC?')) !== null) caps.value = new Set([...caps.value, 'REC']);
  tells = parseLoss(await answers('SYST:STR?')) !== null;
  rangeEnds.value = ENDS;
  if (caps.value.has('ARANGE')) await readEnds();
  sweeps = caps.value.has('SEQ') || (await answers('SOUR:SEQ?')) !== null;
}

/** Lowest and highest switchover point the unit takes, amps. These stand where it does not tell. */
export interface Ends { low: [number, number]; mid: [number, number] }
const ENDS: Ends = { low: [200e-6, 450e-6], mid: [0.02, 0.05] };
export const rangeEnds = signal<Ends>(ENDS);
async function readEnds() {
  const of = async (k: 'low' | 'mid'): Promise<[number, number]> => {
    const q = `CURR:RANG:${k.toUpperCase()}?`, a = parseFloat((await answers(`${q} MIN`)) ?? ''), b = parseFloat((await answers(`${q} MAX`)) ?? '');
    return a > 0 && b > a ? [a, b] : ENDS[k];
  };
  rangeEnds.value = { low: await of('low'), mid: await of('mid') };
}

/** What changes on its own, asked twice a second. */
/** The shown current has a reference taken off, as the unit says: it goes by itself with the output or another set voltage. */
export const zeroRef = signal(false);
/** The unit zeroes its lowest range by itself, output off: 1 to 100 %, 0 = not. */
export const zeroSweep = signal(0);
/** The range the user fixed, 0 to 2, or -1: Auto, or a unit that does not tell. Over its end the unit reads a coarser one. */
export const rangeKept = signal(-1);
/** More current than the fixed range reads. */
export const rangeOver = signal(false);
let rangeLeft = 0;
function useRange(a: string | null) {
  if (a === null) return;
  const s = Number(a.trim());
  rangeOver.value = s === 1;
  if (s >= 2 && s !== rangeLeft) showToast(`Range ${s === 2 ? 'Low' : 'Mid'} changed to High: over 0.25 A.`, 10000, { kind: 'warn' });
  rangeLeft = s >= 2 ? s : 0;
}
function liveQs(): string[] {
  const c = caps.peek(), qs: string[] = [];
  if (c.has('DRIVER')) qs.push('SYST:COMM:DRIV?');
  if (c.has('LIMITS')) qs.push('OUTP:MODE:EVEN?');
  if (tells && Date.now() - lossAt >= 2000) { lossAt = Date.now(); qs.push('SYST:STR?'); }
  if (c.has('BATT')) qs.push('SOUR:BATT?');
  if (sweeps) qs.push('SOUR:SEQ?');
  if (c.has('CV')) qs.push('OUTP:MODE?');
  if (c.has('ATLIMIT')) qs.push('CURR:LIM:STAT?');
  if (c.has('UNZERO')) qs.push('CURR:ZERO:STAT?');
  if (c.has('ZSWEEP')) qs.push('CURR:ZERO:SWE?');
  if (c.has('RSTAT')) qs.push('CURR:RANG:AUTO?', 'CURR:RANG?', 'CURR:RANG:STAT?');
  return qs;
}
function useLive(qs: string[], as: (string | null)[]) {
  qs.forEach((q, i) => {
    const a = as[i], v = a?.split(',').map(Number);
    if (q === 'SYST:COMM:DRIV?') { if (a !== null) driverOther.value = a.trim() === '2'; }
    else if (q === 'OUTP:MODE:EVEN?') useLimits(a);
    else if (q === 'SYST:STR?') useLosses(a);
    else if (q === 'CURR:RANG?') { const amps = num(a), fixed = bool(as[qs.indexOf('CURR:RANG:AUTO?')]) === false; if (amps !== null) rangeKept.value = !fixed ? -1 : amps < 0.002 ? 0 : amps < 0.1 ? 1 : 2; }
    else if (q === 'CURR:RANG:STAT?') useRange(a);
    else if (q === 'CURR:ZERO:SWE?') { if (a !== null) zeroSweep.value = num(a) ?? 0; }
    else if (q === 'CURR:ZERO:STAT?') { if (a !== null) zeroRef.value = a.trim() === '1'; }
    else if (q === 'OUTP:MODE?') { const m = a?.trim().toUpperCase(); outMode.value = m === 'CV' || m === 'CC' || m === 'OFF' ? m : null; }
    else if (q === 'CURR:LIM:STAT?') { const now = a?.trim().toUpperCase() === 'FOLD'; if (now && !folded.peek()) addEvent('Folded back', true, nowS(), 'output'); if (a !== null) folded.value = now; }
    else if (q === 'SOUR:BATT?' && v && v.length >= 6 && v.every(isFinite)) {
      battery.value = { state: v[0], soc: v[1], usedAh: v[2], noLoad: v[3], set: v[4], drop: v[5] };
      drops = v[0] ? [...drops.slice(-19), v[5]] : [];
      peakDrop.value = drops.length ? Math.max(...drops) : 0;
    } else if (q === 'SOUR:SEQ?' && v && v.length >= 4) seqLive.value = { on: v[0] === 1 || v[0] === 2, waits: v[0] === 2, step: v[1], repeat: v[2], seconds: v[3] };
  });
}
async function readLive() { const qs = liveQs(); useLive(qs, await askAll(qs)); }

async function readExt() {
  const next: Record<string, string> = {};
  for (const g of Object.keys(EXT)) if (caps.peek().has(g)) for (const q of EXT[g]) {
    if (q === 'DIG:STAT' && next['DIG:ENAB'] !== '1') continue;  // no levels while the port is off
    const a = await ask(`${q}?`); if (a !== null) next[q] = a.trim();
  }
  ext.value = next;
}
/** A number the unit answered, null while there is none. */
export const extNum = (q: string) => { const v = Number(ext.value[q] ?? NaN); return isFinite(v) ? v : null; };
/** One setting read again (live values such as the digital lines). */
export async function readOne(q: string) {
  const a = await ask(`${q}?`);
  if (a !== null && ext.peek()[q] !== a.trim()) ext.value = { ...ext.peek(), [q]: a.trim() };
}

/** The unit the faults shown are of. */
let faultsOf: string | undefined;
export async function refresh(): Promise<void> {
  await probeCaps();
  const idn = (await ask('*IDN?')) ?? '';
  const [maker, model, serial, fw] = idn.split(',').map(s => s.trim());
  const rest = {
    model: model ? `${maker} ${model}` : maker || '',
    serial: serial ?? '',
    firmware: fw || (await ask('SYST:VERS?')) || '',
    address: unq(await ask('SYST:COMM:LAN:ADDR?')),
    setV: num(await ask('VOLT?')),
    limitA: num(await ask('CURR:LIM?')),
    ovp: num(await ask('VOLT:PROT?')),
    sense: bool(await ask('SYST:RSEN?')),
    discharge: bool(await ask('OUTP:DISC?')),
    rangeAuto: bool(await ask('CURR:RANG:AUTO?')),
  };
  // Last: the others take a while, and these two must not be old when they show.
  const said = await ask('SYST:FAUL?'), output = bool(await ask('OUTP?')), where = link.peek()?.where;
  // No answer is no word that a fault is gone: what this unit said last stays.
  const faults = said ?? (where !== undefined && where === faultsOf ? unit.peek().faults : null);
  if (said !== null) { faultsOf = where; noteFaults(said, output); }
  unit.value = { ...rest, output, faults };
  await readLive();
  await readExt();
}

/** The unit's own input, read with every pass: the toolbar shows it. */
export const supply = signal<Supply | null>(null);
function takeSupply(a: string | null | undefined) {
  if (a == null) return;
  const n = supplyNow(a), o = supply.peek();
  if (n?.src !== o?.src || n?.bad !== o?.bad || n?.volts?.toFixed(2) !== o?.volts?.toFixed(2)) supply.value = n;
}

/** Counts the user's commands: answers read before a command are not used after it. */
let sent = 0;
/** The next settings of the groups to read again, three a pass. */
let extAt = 0;
async function readExtPart(n: number, from: number) {
  const qs = Object.keys(EXT).filter(g => caps.peek().has(g)).flatMap(g => EXT[g]);
  const next: Record<string, string> = {};
  const part = Array.from({ length: Math.min(n, qs.length) }, (_, i) => qs[(extAt + i) % qs.length]);
  (await askAll(part.map(q => `${q}?`))).forEach((a, i) => { if (a !== null) next[part[i]] = a.trim(); });
  extAt = qs.length ? (extAt + n) % qs.length : 0;
  const now = ext.peek();
  if (from === sent && Object.keys(next).some(q => next[q] !== now[q])) ext.value = { ...now, ...next };
}

effect(() => outLog.seen(unit.value.output, nowS(), link.peek()?.id));

/** Twice a second: faults, output and the settings, because the front panel or another program can change them too. */
let poll = 0 as unknown as ReturnType<typeof setInterval>, polling = false, again = false;
/** The unit said that something changed: read at once, and once more when it says so during a read. */
effect(() => { link.value?.onChange?.(() => {
  // A battery or a sequence moves the set voltage all the time: the unit says so 20 times a second, twice a second is enough.
  if (seqLive.peek()?.on || battery.peek()?.state === 1) return;
  if (polling) again = true; else void pass();
}); });
export function startPoll() {
  clearInterval(poll);
  poll = setInterval(() => void pass(), 500);
}
async function pass() {
    if (!link.peek() || polling) return;
    polling = true;
    const from = sent;
    try {
      const live = liveQs(), counted = counts, vin = caps.peek().has('SUPPLY');
      const [f, o, ...rest] = await askAll(['SYST:FAUL?', 'OUTP?', ...live, ...(counted ? ['SYST:SETT:COUN?'] : []), ...(vin ? ['SYST:POW:SOUR?'] : [])]);
      if (vin) takeSupply(rest[rest.length - 1]);
      outLog.seen(bool(o), nowS(), link.peek()?.id);
      if (f === null) return;
      noteFaults(f, bool(o));
      useLive(live, rest);
      const u0 = unit.peek();
      if (counts) {
        // Nothing counted since the last pass: the settings are read again every 5 s only.
        const k = (counted ? rest[live.length] : await ask('SYST:SETT:COUN?')) ?? '';
        // A battery or a sweep moves the set voltage on its own.
        const moving = !!seqLive.peek()?.on || !!battery.peek()?.state;
        const same = !moving && k !== '' && k === lastCount && ++idle < 10;
        if (from !== sent) return;
        if (same) { if (u0.faults !== f || (o !== null && u0.output !== bool(o))) unit.value = { ...u0, faults: f, output: o === null ? u0.output : bool(o) }; return; }
        if (k !== lastCount) changed.value++;
        idle = 0; lastCount = k;
      }
      const q = await askAll(['VOLT?', 'CURR:LIM?', 'VOLT:PROT?', 'SYST:RSEN?', 'OUTP:DISC?', 'CURR:RANG:AUTO?']);
      const v = { setV: num(q[0]), limitA: num(q[1]), ovp: num(q[2]) }, b = { sense: bool(q[3]), discharge: bool(q[4]), rangeAuto: bool(q[5]) };
      if (from !== sent) { lastCount = ''; return; }
      // An answer that did not come leaves the last one in place.
      const u = unit.peek(), got = Object.fromEntries(Object.entries({ output: bool(o), ...v, ...b }).filter(e => e[1] !== null));
      const n: typeof u = { ...u, faults: f, ...got };
      if ((Object.keys(n) as (keyof typeof n)[]).some(k => n[k] !== u[k])) unit.value = n;
      await readExtPart(counts ? 99 : 3, from);
    } finally {
      polling = false;
      if (again) { again = false; setTimeout(() => void pass(), 50); }
    }
}

function refused(e: unknown, cmd: string) {
  const msg = refusalWords((e as Error).message || `${cmd.split(' ')[0]} refused.`);
  lastError.value = msg;
  if (e instanceof LimitError) { const k = e.k; showToast(msg, 6000, { kind: 'error', action: { label: 'Change limit', run: () => limitHook.change(k) } }); }
  else showToast(msg, 5000, { kind: 'error' });
}
/** The commands of one user action, in order, stopping at the first refusal; then the state is read back. */
export async function sendAll(cmds: string[]): Promise<boolean> {
  const l = link.value; if (!l) return false;
  // The recording mark on the unit's display belongs to the client that drives.
  if (drivenElsewhere.peek() && cmds[0]?.startsWith('SYST:REC ')) return false;
  let ok = true;
  sent++;
  for (const c of cmds) {
    try { await l.scpi(c); lastError.value = null; } catch (e) { ok = false; refused(e, c); break; }
  }
  await refresh();
  sent++;
  return ok;
}
/** Changes that do not depend on each other: a refused one does not stop the rest. One reading back for all. */
export async function sendEach(cmds: string[]): Promise<boolean[]> {
  const l = link.value, done: boolean[] = cmds.map(() => false);
  if (!l || !cmds.length) return done;
  sent++;
  for (let i = 0; i < cmds.length; i++) {
    try { await l.scpi(cmds[i]); lastError.value = null; done[i] = true; } catch (e) { refused(e, cmds[i]); }
  }
  await refresh();
  sent++;
  return done;
}
/** One command the user asked for. A refusal shows as a toast. */
export const send = (cmd: string) => sendAll([cmd]);
