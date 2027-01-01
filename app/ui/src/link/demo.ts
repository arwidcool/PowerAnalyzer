// Demo link: a made-up unit for development, the same signal the approved mockup drew (an MCU with a radio on
// 3.3 V: 4.2 uA asleep, a 2.1 mA tick every 250 ms, a radio burst up to about 118 mA every second). Frames carry the
// real PAS1 layout and the real code scale (pa-dsp convert.rs nominal chain), ranges switch at 400 uA and 40 mA
// like the unit. With a battery and a sequence
// that really run. It has the commands of the firmware, its words and its refusals, and no more. ?fw=old answers like the first
// firmware: -113 to the new commands. ?fw=full adds what no firmware has yet. ?nowire: nothing on the logic port. ?driver=2: another page drives, this one may only ask. ?driver=raw: another client
// drives, settings still pass, as on port 5025. ?gaps: samples lost, skipped and not measured in turn.
import type { Link } from './types';
import { encodeFrame, F_CORR, F_ON } from './pas1.ts';
import { parseLine, argList, type Cmd } from '../state/scpi.ts';
import { ScpiError, DemoCard, address, choice, conflict, err, micro, none, number, onOff, value } from './demoparse.ts';
import { ocvAt, drain, isEmpty, POINTS } from '../state/battmath.ts';
import { DemoLogic } from './demologic.ts';
import { DemoGuide } from './democal.ts';

const VREF_UV = 2_500_000, INA_REF_UV = 50_080, V_DIV = 0.153976;
const GAIN = [4000, 40, 0.4];
const code = (uv: number) => Math.max(0, Math.min(65535, Math.round(uv * 65536 / VREF_UV)));
const iCode = (amps: number, r: number) => code(INA_REF_UV + amps * GAIN[r] * 1e6);
const vCode = (volts: number) => code(volts * V_DIV * 1e6);
// Made-up board errors, as large as a real board's: gain of each range (Q24), its own draw through the shunt, the
// voltage reading. The codes carry them, the frame header takes them off (docs/CORRECTION-FIRMWARE-SPEC.md).
const DG = [335_544, -67_109, 167_772], DRAW_A_PER_V = 14e-6, V_ADD_UV = 3000;

// In an array: a plain variable makes a new number object for every sample, and clearing them stops the page.
const seed = new Float64Array([7]);
const rnd = () => { seed[0] = (seed[0] * 16807) % 2147483647; return seed[0] / 2147483647; };
const gauss = () => { let s = 0; for (let i = 0; i < 4; i++) s += rnd(); return (s - 2) * 0.87; };
// ?busy: a device awake, 185 mA for 0.1 ms every 0.4 ms: 20,000 pulses in 8 s.
let BUSY = false;
function cur(t: number) {
  if (BUSY) { const x = (t % 0.0004) * 1e4, n = 1.5e-3 * gauss(); return x < 0.6 ? 0.18 * Math.sin(Math.PI * x / 0.6) ** 2 + n : x < 1.2 ? n - 0.008 : n; }
  const ph = ((t % 1) + 1) % 1, q = ((t % 0.25) + 0.25) % 0.25;
  let i = 4.2e-6 * (1 + 0.06 * gauss());
  if (q > 0.020 && q < 0.0245) i = 2.1e-3 * (1 + 0.03 * gauss());
  if (q > 0.0245 && q < 0.0262) i = 0.35e-3 * (1 + 0.05 * gauss());
  if (ph > 0.62 && ph < 0.6232) { i = 42e-3 * (1 + 0.04 * gauss()); if (ph < 0.6203) i = 96e-3 + 22e-3 * rnd(); }
  if (ph > 0.6232 && ph < 0.6292) i = 18.5e-3 * (1 + 0.03 * gauss());
  if (ph > 0.6292 && ph < 0.6300) i = 5.5e-3;
  return i;
}

/** SYST:CAP? of the firmware, word for word (src/net/Scpi.cpp), less the four words about the WebSockets. */
export const CAPS = 'BATT,SEQ,RELAY,PROT,ARANGE,CV,CAL,PANEL,CLOCK,LAN,TRIG,LOGIC,RESTART,SUPPLY,FAULTLOG,DRIVER,STARTZERO,FILES,FACTORY,LIMITS,DIGIO,DIGLIST,SEQSTART,ATLIMIT,RSTAT,CURCAL,QZERO,UNZERO,CHARGE1,ZSWEEP,TRIGIN,USBNET';
/** ?fw=full: what no firmware has yet. Buses and outputs of the logic port, the card log. */
const MORE = ',CARD,DIGBUS,DIGOUT';
/** Commands the firmware does not have. */
const NOT_YET = /^(MMEM:(CARD|LOG|EJEC|FORM)|DIG:(PULS|MODE|SPI|I2C|UART))/;
/** Commands today's firmware already knows. */
const OLD = new Set(['*IDN', '*CLS', '*OPC', '*RST', '*STB', 'SYST:ERR', 'SYST:VERS', 'SYST:FAUL', 'SYST:FAUL:CLE', 'SYST:HARD', 'SYST:PAN',
  'SYST:COMM:LAN:ADDR', 'SYST:RSEN', 'SYST:PRES', 'OUTP', 'OUTP:DISC', 'VOLT', 'CURR', 'VOLT:PROT', 'CURR:RANG', 'CURR:RANG:AUTO', 'CURR:ZERO']);

/** ?fw=panel: today's firmware with the front panel's sweep and settings count. */
const PANELFW = new Set([...OLD, 'CURR:LIM', 'SYST:SETT:COUN', 'SOUR:SEQ']);

let recMark = '0';
const undef = () => err(-113);
/** Switchover points the unit takes, amps. */
const LOW_ENDS = [0.0002, 0.00045] as const, MID_ENDS = [0.02, 0.05] as const;
const range = () => err(-222);

export interface SeqStep { shape: string; v: number; a: number; ramp: number; hold: number; stop: number }

export function demoLink(q = typeof location !== 'undefined' ? location.search : ''): Link {
  const known = /[?&]fw=old\b/.test(q) ? OLD : /[?&]fw=panel\b/.test(q) ? PANELFW : null;
  const full = /[?&]fw=full\b/.test(q), driver = /[?&]driver=(2|raw)\b/.exec(q)?.[1], gaps = /[?&]gaps\b/.test(q); BUSY = /[?&]busy\b/.test(q);
  let changes = 0;
  const errors: ScpiError[] = [], card = new DemoCard(), up = performance.now();
  // Newest first. No time: from before the last restart.
  const past: { code: number; name: string; at: number | null; value: number }[] = [
    { code: 35, name: 'Current limit trip', at: up - 95_000, value: 3312 }, { code: 33, name: 'Over-voltage', at: null, value: 3642 }];
  const trip = (code: number, name: string, v: number) => { fault = `${code},"${name}"`; past.unshift({ code, name, at: performance.now(), value: v }); past.length = Math.min(16, past.length); };
  // Limiting since the last OUTP:MODE:EVEN?: how often, how long.
  const lims = { n: 0, s: 0 };
  // Frames that did not go out, by reason (SYST:STR?).
  const gone = [0, 0, 0, 0];
  let restart = 0;
  const defaults = () => Object.assign(st, { volt: 0, curr: 0.5, ovp: 16, outp: false, disc: false, auto: true, sense: false, rel: 'AUTO', discAuto: true, discTime: 10,
    trip: 3.3, tripDel: 0.005, short: true, pow: 5, vmax: 15.2, imax: 3.3, low: 0.0004, mid: 0.04, zeroAuto: true, hide: 0, at: 'HOLD', atDel: 0.1, brig: 100, start: 'HOME', trig: 'OFF', edge: 'RISE' });
  /** The output goes off and what runs stops, as when the unit starts again. The link of the demo stays. */
  const reboot = () => { st.outp = false; sq.on = false; batt.state = 0; restart = performance.now() + 1500; };
  /** The fixed range, 0 to 2, and the one read: coarser once the current is over its end. */
  // Calibrate current, ?curcal=cold or load. The whole run takes 20 s here.
  const calI = { cold: /curcal=cold/.test(q), load: /curcal=load/.test(q), t0: -1, end: 0 };
  const curcal = () => {
    const s = calI.t0 < 0 ? 0 : (performance.now() - calI.t0) / 1000, up = calI.cold ? 260 : 4350;
    if (!calI.end && calI.t0 >= 0 && calI.load && s > 3) calI.end = 3;
    if (!calI.end && s > 20) calI.end = 2;
    const st = calI.end || (calI.t0 < 0 ? 0 : 1), p = Math.min(100, s * 5);
    return `${st},${p.toFixed(0)},${Math.max(0, Math.round((100 - p) * 2))},${p < 30 ? 0 : p < 95 ? 1 : 2},0.00000012,0.0000032,0.000067,${calI.load ? 0.00124 : 0},${up}`;
  };
  const kept = () => (st.auto ? 0 : st.rang <= 0.0006 ? 0 : st.rang <= 0.06 ? 1 : 2);
  let rng = 0, overAt = -1e9;
  let seq = 0, n = 0, timer = 0 as unknown as ReturnType<typeof setInterval>;
  const st = {
    volt: 3.3, curr: 0.5, ovp: 3.6, outp: true, disc: false, auto: true, rang: 0.0001, sense: false,
    rel: 'AUTO', discAuto: true, first: false, discTime: 2, trip: 3.3, tripDel: 0.002, short: true, pow: 5, vmax: 15.2, imax: 3.3,
    low: 0.0004, mid: 0.04, zeroAuto: true, hide: 0,
    brig: 80, start: 'HOME', at: 'HOLD', atDel: 0.1, clockOff: 0, card: true, log: false, logInt: 1,
    dhcp: true, addr: '192.168.1.50', mask: '255.255.255.0',
    trig: 'OFF', trigAct: 'NONE', trigWhen: 'BUS', trigIn: 0, trigN: 0, edge: 'RISE', pulsD: 0, pulsW: 100e-6, level: 3.3,
  };
  // ?fault=ovp starts the demo in an over-voltage trip (screen 06): output off until SYST:FAUL:CLE.
  let fault = /[?&]fault=ovp\b/.test(q) ? '33,"Over-voltage"' : '';
  if (fault) st.outp = false;
  // ?fault=disturbed: every reading off until the power is off for 30 s. The output stays on.
  if (/[?&]fault=disturbed\b/.test(q)) fault = '56,"Disturbed. Restart the unit."';
  // ?fault=warn: a fault that leaves the output on. ?fault=watchdog: off by the watchdog.
  if (/[?&]fault=warn\b/.test(q)) fault = '38,"fonts"';
  if (/[?&]fault=watchdog\b/.test(q)) { fault = '59,"Watchdog. Output off."'; st.outp = false; }
  // ?at=fold|trip: the choice at the limit. ?short: the output is shorted from 3 s on. Fold back: 100 mA after 40 ms.
  const at = /[?&]at=(hold|fold|trip)\b/i.exec(q)?.[1]; if (at) st.at = at.toUpperCase();
  const shorted = /[?&]short\b/.test(q);
  let atSince = -1, foldNow = false;
  // ?fault=mid trips after 4 s: the output climbs from its set voltage over the trip in 2 ms, then it is cut.
  let trips = /[?&]fault=mid\b/.test(q);
  const batt = { curve: null as number[] | null, cap: 2.5, soc: 100, res: 0.03, cut: 3.0, spe: 1, empt: 'OFF', state: 0, used: 0, set: 0, drop: 0, held: 0 };
  const cal = { state: 0, item: 'none', point: 0, micro: 0, unsaved: false, ready: 0 };
  const sq = { steps: [] as SeqStep[], rep: 1, on: false, step: 0, run: 1, t: 0, total: 0, from: 0, v: 0, a: 0 };
  let clipped = false, zeroTill = 0;
  const logic = new DemoLogic((code, msg) => new ScpiError(code, msg), /[?&]nowire\b/.test(q));
  if (fault) logic.reset();

  /** The set voltage with the battery or the sequence in charge. */
  const setNow = () => (batt.state === 1 || batt.state === 2 || (batt.state === 3 && batt.empt === 'HOLD') ? batt.set : sq.on ? sq.v : st.volt);
  const limNow = () => (sq.on ? sq.a : st.curr);

  function battTick(mean: number, dt: number) {
    if (batt.state !== 1 || !batt.curve || !st.outp) return; // the output is off: it waits
    if (st.outp) {
      const r = drain(batt.soc, batt.used, mean, dt, batt.cap, batt.spe);
      batt.soc = r.soc; batt.used = r.usedAh;
    }
    const volts = ocvAt(batt.curve, batt.soc) - mean * batt.res;
    batt.set = ocvAt(batt.curve, batt.soc);
    if (st.outp && isEmpty(batt.soc, volts, batt.cut)) {
      batt.state = 3;
      if (batt.empt === 'OFF') st.outp = false; else batt.set = Math.max(0, volts);
    }
  }

  function seqTick(peak: number, dt: number) {
    if (!sq.on || !st.outp) return;
    const s = sq.steps[sq.step];
    sq.t += dt; sq.total += dt;
    const len = (s.shape === 'SIN' || s.shape === 'SQU' ? 0 : s.ramp) + s.hold;
    if (s.stop > 0 && peak > s.stop) { sq.on = false; st.outp = false; return; }
    if (s.shape === 'RAMP') sq.v = sq.t < s.ramp ? sq.from + (s.v - sq.from) * (sq.t / s.ramp) : s.v;
    else if (s.shape === 'SIN' || s.shape === 'SQU') {
      // Swings between the voltage before the step and its own; "ramp" is the period.
      const ph = (sq.t / Math.max(1e-3, s.ramp)) % 1, mid = (sq.from + s.v) / 2, amp = (s.v - sq.from) / 2;
      sq.v = mid + amp * (s.shape === 'SIN' ? -Math.cos(2 * Math.PI * ph) : ph < 0.5 ? 1 : -1);
    } else sq.v = s.v;
    sq.a = s.a;
    if (sq.t >= len) {
      // The rest of the frame counts for the next step, so a run keeps its length.
      sq.t -= len; sq.from = sq.v = s.v; sq.step++;
      if (sq.step >= sq.steps.length) {
        sq.step = 0; sq.run++;
        if (sq.run > sq.rep) { sq.on = false; sq.run = sq.rep; st.volt = s.v; st.outp = false; }
      }
    }
  }

  const subs = new Set<(b: Uint8Array) => void>();
  const N = 2000; // aggregate samples per frame: 1000 current + 1000 voltage, 2.5 ms
  const t0 = performance.now();
  const codes = new Uint16Array(N), flags = new Uint8Array(N); // encodeFrame copies them
  const board = known === null; // firmware that sends its correction
  // ?move: the current has no value for 0.3 s of every 2 s, as while the output voltage moves.
  const move = /[?&]move\b/.test(q), late = /[?&]late\b/.test(q);
  // SENS:CURR:HIDE: no current for that long after the output voltage changed.
  // The reference of the zero with the output on, A. The output or another set voltage takes it away.
  let ref = 0, refSet = NaN, meanI = 0;
  let lastOut = NaN, hideTill = -1, lost = 0, cc = false;
  /** Mean volts and amps of the last 4 frames, 10 ms: what MEASure answers. */
  const last: [number, number][] = [];
  const meas = (): [number, number] => { const n = last.length || 1; return [last.reduce((s, x) => s + x[0], 0) / n, last.reduce((s, x) => s + x[1], 0) / n]; };
  const tick = () => {
    // ?late: from 12 s on the data comes 0.3 s late, for 1 s in every 12 s, as over a network that stalls.
    const up = (performance.now() - t0) / 1000, due = Math.floor((up - (late && up >= 12 && up % 12 < 1 ? 0.3 : 0)) * 400_000);
    while (n + N / 2 <= due) {
      // ?gaps: every 4 s 15 ms do not arrive, then 15 ms are skipped, then 15 ms are not measured.
      const g = gaps ? (n / 400_000) % 4 : 0;
      if (g >= 1 && g < 1.015) { n += N / 2; lost += N; gone[Math.floor(n / 1_600_000) % 4] += N / 2048; continue; }
      const state = g >= 2 && g < 2.015 ? 0x10 : g >= 3 && g < 3.015 ? 0x20 : 0;
      let first = n, sum = 0, sumV = 0, peak = 0, clip = false;
      let on = st.outp, draw = 0;
      const set = setNow(), lim = limNow(), bat = batt.state === 1 || batt.state === 2;
      const out = on ? set : 0;
      if (ref && (!on || Math.abs(set - refSet) > 1e-6)) ref = 0;
      if (Math.abs(out - lastOut) > 1e-6) hideTill = first + st.hide * 400_000;
      lastOut = out;
      const none = (move && (first / 400_000) % 2 < 0.3) || first < hideTill;
      for (let k = 0; k < N; k += 2) {
        const s = n / 400_000;
        let amps = on ? cur(s) : 0, v = bat ? set - amps * batt.res : set - amps * 0.031;
        // Over the current limit the unit regulates current and the voltage gives way.
        if (shorted && s >= 3 && on) {
          if (atSince < 0) atSince = s;
          const over = s - atSince;
          foldNow = st.at === 'FOLD' && over > 0.04 && lim > 0.1;
          amps = foldNow ? 0.1 : lim; v = amps * 0.02; clip = true;
          if (st.at === 'TRIP' && over >= st.atDel) { trip(58, 'LIMIT_OFF', Math.round(lim * 1000)); st.outp = on = false; amps = v = 0; atSince = -1; foldNow = false; }
        } else if (amps > lim) { v *= lim / amps; amps = lim; clip = true; }
        if (trips && s >= 4 && on) {
          v += (s - 4) / 0.002 * (st.ovp + 0.02 - set);
          if (v >= st.ovp + 0.0195) { trips = false; trip(33, 'Over-voltage', Math.round(v * 1000)); st.outp = on = false; amps = 0; }
        }
        sum += amps; peak = Math.max(peak, amps);
        rng = Math.max(kept(), amps < st.low ? 0 : amps < st.mid ? 1 : 2);
        if (!st.auto && rng > kept()) overAt = performance.now();
        const vo = on ? v + 38e-6 * gauss() : 0.0004;
        sumV += vo;
        if (board) {
          if (!k) draw = DRAW_A_PER_V * vo;
          codes[k] = vCode(vo - V_ADD_UV * 1e-6);
          codes[k + 1] = iCode((amps + draw) / (1 + DG[rng] / 2 ** 24), rng);
        } else { codes[k] = vCode(vo); codes[k + 1] = iCode(amps, rng); }
        flags[k] = 3 | state; flags[k + 1] = rng | state;
        n++;
      }
      clipped = clip;
      const dt = N / 2 / 400_000;
      if (clip) { if (!cc) lims.n++; lims.s += dt; }
      cc = clip;
      const mean = sum / (N / 2); meanI += (mean - meanI) * 0.01;
      last.push([sumV / (N / 2), mean]); if (last.length > 4) last.shift();
      if (bat) batt.drop = Math.max(batt.drop, peak * batt.res);
      battTick(mean, dt);
      seqTick(peak, dt);
      const fr = encodeFrame({ seq, first: seq * N, lostGap: lost, flags: (on ? F_ON : 0) | (board ? F_CORR : 0) | rng,
        g24: board ? (seq & 1 ? V_ADD_UV : ref && ((seq >> 1) & 7) === 3 ? 0x7FFFFF : ref && ((seq >> 1) & 7) === 4 ? Math.round(ref * 1e6) : DG[(seq >> 1) & 7] ?? 0) : 0, corrNa: !board ? 0 : none ? -(2 ** 31) : Math.round((-draw - ref) * 1e9), logicMask: logic.mask }, codes, flags, logic.sample(first, N / 2));
      seq++; lost = 0;
      subs.forEach(cb => cb(fr));
    }
  };
  timer = setInterval(tick, 5);

  /** One pulse a second on the trigger port, as sample numbers of the frames. */
  const pulsesIn = () => {
    if (st.trig !== 'IN') return `1,${st.trigN}`;
    const now = seq * N, S = 800_000;
    if (!st.trigIn) st.trigIn = Math.ceil((now + 1) / S);
    while (st.trigIn * S < now) { st.trigIn++; st.trigN++; }
    return [1, st.trigN, ...Array.from({ length: Math.min(16, st.trigN) }, (_, i) => (st.trigIn - 1 - i) * S)].join(',');
  };

  const b = (v: boolean) => (v ? '1' : '0');

  const guide = new DemoGuide(q, on => { st.outp = on; });

  function query(key: string, args: string): string {
    if (key.startsWith('CAL:GUID:')) return guide.query(key, args);
    if (!full && (key === 'DIG:DIR' || key === 'DIG:OUTP')) return '0'; // inputs only
    if (!full && key === 'DIG:STAT' && logic.query('DIG:ENAB', '') === '0') throw conflict('logic port off');
    if (key.startsWith('DIG:')) return logic.query(key, args);
    if (args && !/^(MMEM:CAT|VOLT|CURR)/.test(key)) throw err(-108);
    switch (key) {
      // As the unit writes them (src/net/Scpi.cpp putMeas): volts, amps, watts.
      case 'MEAS:VOLT': return meas()[0].toFixed(6);
      case 'MEAS:CURR': return meas()[1].toFixed(9);
      case 'MEAS:POW': return (meas()[0] * meas()[1]).toFixed(9);
      case 'MEAS': case 'READ': { const [v, i] = meas(); return `${v.toFixed(6)},${i.toFixed(9)},${(v * i).toFixed(9)}`; }
      case '*IDN': return 'PowerAnalyzer,Demo,0,0';
      case '*OPC': return '1';
      case '*STB': return '0';
      case '*TST': return '0';
      case 'SYST:ERR': { const e = errors.shift(); return e ? `${e.code},"${e.message.replace(/\.$/, '')}"` : '0,"No error"'; }
      case 'SYST:VERS': return 'demo';
      case 'SYST:CAP': return CAPS + (full ? MORE : '');
      case 'SENS:CURR:CAL:STAT': return curcal();
      case 'CURR:CAL:STAT': return curcal();
      case 'SYST:POW:SOUR': return 'USB,20.940';
      case 'SYST:FAUL:LOG': return past.map(f => `${f.code},"${f.name}",${f.at === null ? '9.91E+37' : Math.round((performance.now() - f.at) / 1000)},${f.value}`).join(',') || '0,"No fault",0,0';
      case 'SYST:COMM:DRIV': return driver ? '2' : '1';
      case 'SYST:STR': { const f = gone.map(Math.round); return [f.reduce((s, x) => s + x, 0), ...f].join(','); }
      case 'MMEM:CAT': return card.list(args);
      case 'CURR:ZERO:AUTO': return b(st.zeroAuto);
      case 'OUTP:MODE:EVEN': { const r = `${lims.n},${micro(lims.s)}`; lims.n = lims.s = 0; return r; }
      case 'SYST:SETT:COUN': return String(changes);
      case 'SYST:FAUL': return fault || '0,"No fault"';
      // bits 0-19 as the firmware (ScpiBoard.cpp hardware()), input and pump in mV
      case 'SYST:HARD': return `${1003143 | (st.outp ? 8 : 0) | (st.disc ? 16 : 0)},20940,29810`;
      case 'SYST:PAN': return (/[?&]solo\b/.test(q) ? '0' : '2') + ',20940,23600,0,0,312,1';
      case 'SYST:COMM:LAN:ADDR': return `"${st.addr}"`;
      case 'SYST:COMM:LAN:DHCP': return b(st.dhcp);
      case 'SYST:COMM:LAN:MASK': return `"${st.mask}"`;
      case 'SYST:COMM:LAN:LINK': return '100,FULL';
      case 'SYST:COMM:USB:LINK': return '5000,"10.77.0.1"';
      case 'SYST:RSEN': return b(st.sense);
      case 'VOLT': return micro(setNow());
      case 'CURR': return micro(limNow());
      case 'CURR:LIM:MODE': return st.at;
      case 'CURR:LIM:DEL': return micro(st.atDel);
      case 'CURR:LIM:STAT': return foldNow && st.outp ? 'FOLD' : fault.startsWith('58') ? 'TRIP' : clipped && st.outp ? 'LIM' : 'NONE';
      case 'CURR:HIDE': return micro(st.hide);
      case 'CURR:ZERO:STAT': return b(ref !== 0);
      case 'CURR:ZERO:SWE': return /[?&]zerosweep\b/.test(q) ? '40' : '0';
      case 'CURR:ZERO': return performance.now() < zeroTill ? '1' : '0';
      case 'VOLT:PROT': return micro(st.ovp);
      case 'VOLT:MAX': return micro(st.vmax);
      case 'CURR:MAX': return micro(st.imax);
      case 'CURR:PROT': return micro(st.trip);
      case 'CURR:PROT:DEL': return micro(st.tripDel);
      case 'POW:LIM': return micro(st.pow);
      case 'OUTP': return b(st.outp);
      case 'OUTP:MODE': return !st.outp ? 'OFF' : clipped ? 'CC' : 'CV';
      case 'OUTP:REL': return st.rel;
      case 'OUTP:DISC': return b(st.disc);
      case 'OUTP:REL:CHAR': return b(st.first);
      case 'OUTP:DISC:AUTO': return b(st.discAuto);
      case 'OUTP:DISC:TIME': return micro(st.discTime);
      case 'OUTP:PROT:SHOR': return b(st.short);
      case 'CURR:RANG': return st.rang <= 600e-6 ? '0.000600' : st.rang <= 0.06 ? '0.060000' : '3.300000';
      case 'CURR:RANG:AUTO': return b(st.auto);
      case 'CURR:RANG:MODE': return 'SOFT';
      case 'CURR:RANG:LOW': return micro(args ? value(argList(args), 'A', ...LOW_ENDS, 0.0004) : st.low);
      case 'CURR:RANG:MID': return micro(args ? value(argList(args), 'A', ...MID_ENDS, 0.04) : st.mid);
      case 'CURR:RANG:TIME': return '0.000013';
      case 'CURR:RANG:STAT': return b(!st.auto && st.outp && performance.now() - overAt < 1000);
      case 'SOUR:BATT:CURV': return (batt.curve ?? []).join(',') || '0';
      case 'SOUR:BATT:CAP': return micro(batt.cap);
      case 'SOUR:BATT:SOC': return micro(batt.soc);
      case 'SOUR:BATT:RES': return micro(batt.res);
      case 'SOUR:BATT:CUT': return micro(batt.cut);
      case 'SOUR:BATT:SPE': return batt.spe.toString();
      case 'SOUR:BATT:EMPT': return batt.empt;
      case 'SOUR:BATT:STAT': return batt.state === 1 ? 'ON' : batt.state === 2 ? 'PAUS' : 'OFF';
      case 'SOUR:BATT': {
        const r = `${batt.state},${batt.soc.toFixed(3)},${batt.used.toPrecision(6)},${(batt.curve ? ocvAt(batt.curve, batt.soc) : 0).toFixed(4)},${setNow().toFixed(4)},${batt.drop.toFixed(5)}`;
        batt.drop = 0;
        return r;
      }
      case 'SOUR:SEQ:ADD': {
        const x = sq.steps[Number(args) - 1]; if (!x) throw range();
        return [x.shape, micro(x.v), micro(x.a), x.ramp.toFixed(4), x.hold.toFixed(4), micro(x.stop)].join(',');
      }
      case 'SOUR:SEQ:REP': return sq.rep.toString();
      case 'SOUR:SEQ:STAT': return b(sq.on);
      case 'SOUR:SEQ': return `${!sq.on ? 0 : st.outp ? 1 : 2},${sq.on ? sq.step + 1 : 0},${sq.run},${sq.total.toFixed(2)}`;
      case 'CAL:STAT': {
        if (cal.state === 1 && performance.now() > cal.ready) { cal.state = 2; cal.micro = cal.item === 'iset' ? [100, 500, 1000, 2000, 3000][cal.point - 1] * 1000 : /^(vset|ldo|ads)/.test(cal.item) ? (cal.point === 1 ? 1_000_000 : 14_000_000) : 100; }
        return `${cal.state},${cal.item.toUpperCase()},${cal.point},${(cal.micro / 1e6).toFixed(6)},${b(cal.unsaved)},20261201,251`;
      }
      case 'SYST:REC': return recMark;
      case 'SYST:PAN:BRIG': return st.brig.toString();
      case 'SYST:PAN:STAR': return st.start;
      case 'SYST:TIME': { const d = new Date(Date.now() + st.clockOff); return `${d.getHours()},${d.getMinutes()},${d.getSeconds()}`; }
      case 'SYST:DATE': { const d = new Date(Date.now() + st.clockOff); return `${d.getFullYear()},${d.getMonth() + 1},${d.getDate()}`; }
      case 'MMEM:CARD': return st.card ? '1,31914,30211' : '0,0,0';
      case 'MMEM:LOG': return b(st.log);
      case 'MMEM:LOG:INT': return micro(st.logInt);
      case 'TRIG:PORT': return st.trig;
      case 'TRIG:EDGE': return st.edge;
      case 'TRIG:ACT': return st.trigAct;
      case 'TRIG:WHEN': return st.trigWhen;
      case 'TRIG:EVEN': return pulsesIn();
      case 'TRIG:PULS': return `${micro(st.pulsD)},${micro(st.pulsW)}`;
      default: throw undef();
    }
  }

  function set(c: Cmd, key: string) {
    const a = argList(c.args);
    if (!full && key === 'DIG:DIR' && a[0] === '0') return;
    if (!full && (key === 'DIG:DIR' || key === 'DIG:OUTP')) throw conflict('inputs only');
    if (sq.on && /^(VOLT|CURR|SOUR:SEQ:(CLE|ADD|REP)|CURR:ZERO|CURR:ZERO:FULL)$/.test(key)) throw conflict('sequence on');
    if (key.startsWith('DIG:')) { logic.set(key, a); return; }
    if (key.startsWith('CAL:GUID:')) { guide.command(key, a); return; }
    switch (key) {
      case '*RST': logic.reset(); return;
      case '*CLS': case '*OPC': return;
      case '*TRG': none(a); return;
      case 'SYST:FAUL:CLE': none(a); fault = ''; return;
      case 'SYST:REB': none(a); reboot(); return;
      case 'SYST:FACT': none(a); reboot(); defaults(); return;
      case 'MMEM:DEL': card.remove(c.args); return;
      case 'CURR:ZERO:AUTO': st.zeroAuto = onOff(a); return;
      case 'SYST:PRES': none(a); st.outp = false; return;
      case 'SYST:RSEN': st.sense = onOff(a); return;
      case 'VOLT': st.volt = value(a, 'V', 0, st.vmax); if (batt.state) batt.state = 0; return;
      case 'CURR': st.curr = value(a, 'A', 0, st.imax); return;
      case 'VOLT:PROT': st.ovp = value(a, 'V', 0.1, 16, 16); return;
      case 'VOLT:MAX': { const v = value(a, 'V', 0, 15.2, 15.2); if (setNow() > v) throw conflict('lower the voltage first'); st.vmax = v; return; }
      case 'CURR:MAX': { const v = value(a, 'A', 0.001, 3.3, 3.3); if (limNow() > v) throw conflict('lower the current limit first'); st.imax = v; return; }
      case 'CURR:LIM:MODE': st.at = choice(a, ['HOLD', 'FOLD', 'TRIP']); return;
      case 'CURR:LIM:DEL': st.atDel = Math.min(10, Math.max(0.001, +value(a, 'S', 0.001, 10, 0.1).toPrecision(1))); return;
      case 'CURR:PROT': st.trip = value(a, 'A', 0.001, 3.3, 3.3); return;
      case 'CURR:PROT:DEL': st.tripDel = value(a, 'S', 0, 1, 0.005); return;
      case 'POW:LIM': st.pow = value(a, 'W', 1, 5, 5); return;
      case 'OUTP': {
        const on = onOff(a);
        if (on && fault) throw conflict('Output refused: clear the fault first');
        if (on && performance.now() < restart) throw conflict('restarting');
        if (on && !st.outp && !limNow()) throw conflict('set CURR first');
        if (on && !st.outp && st.rel === 'OPEN') throw conflict('output relay set to open');
        if (on) st.disc = false;
        st.outp = on; if (!on) { sq.on = false; if (st.rel === 'CLOS') st.rel = 'AUTO'; } return;
      }
      case 'OUTP:REL': { const w = choice(a, ['AUTO', 'OPEN', 'CLOSed']); if (w === 'CLOS' && !st.outp) throw conflict('output off'); if (w === 'OPEN') { st.outp = false; sq.on = false; } st.rel = w; return; }
      case 'OUTP:DISC': { const on = onOff(a); if (on && st.outp) throw conflict('output on'); st.disc = on; return; }
      case 'OUTP:REL:CHAR': st.first = onOff(a); return;
      case 'OUTP:DISC:AUTO': st.discAuto = onOff(a); return;
      case 'OUTP:DISC:TIME': st.discTime = value(a, 'S', 1, 10, 10); return;
      case 'OUTP:PROT:SHOR': st.short = onOff(a); return;
      case 'CURR:HIDE': st.hide = Math.ceil(value(a, 'S', 0, 1) * 100 - 1e-9) / 100; return;
      case 'CURR:ZERO': case 'CURR:ZERO:FULL': { none(a); const full = key === 'CURR:ZERO:FULL'; if (batt.state === 1) throw conflict('battery on'); if (!st.outp) zeroTill = performance.now() + (full ? 11000 : 600); else { ref = meanI; refSet = setNow(); } return; }
      case 'CURR:ZERO:CLE': none(a); ref = 0; return;
      case 'CURR:RANG': st.rang = value(a, 'A', 0, 3.3); st.auto = false; return;
      case 'CURR:CAL': calI.t0 = performance.now(); calI.end = 0; st.outp = false; return;
      case 'CURR:CAL:ABOR': calI.end = 4; return;
      case 'CURR:RANG:AUTO': { const on = onOff(a); if (!on && st.auto) st.rang = [0.0006, 0.06, 3.3][st.outp ? rng : 0]; st.auto = on; return; } // off: the range of the moment
      case 'CURR:RANG:MODE': choice(a, ['SOFT']); return; // the comparators are no choice any more
      case 'CURR:RANG:LOW': st.low = value(a, 'A', ...LOW_ENDS, 0.0004); return;
      case 'CURR:RANG:MID': st.mid = value(a, 'A', ...MID_ENDS, 0.04); return;
      case 'SOUR:BATT:CURV': {
        if (batt.state) throw conflict('battery on');
        if (a.length !== POINTS) throw err(a.length < POINTS ? -109 : -108);
        const v = a.map(x => number(x, 'V'));
        if (v.some((x, i) => x > 15 || (i > 0 && x < v[i - 1])) || !v[POINTS - 1]) throw range();
        batt.curve = v; return;
      }
      case 'SOUR:BATT:CAP': if (batt.state) throw conflict('battery on'); batt.cap = value(a, 'H', 1e-4, 1000, 1); return;
      case 'SOUR:BATT:SOC': batt.soc = value(a, '%', 0, 100, 100); batt.used = 0; if (batt.state === 3 && batt.soc > 0) batt.state = 2; if (batt.curve) batt.set = ocvAt(batt.curve, batt.soc); return;
      case 'SOUR:BATT:RES': if (batt.state) throw conflict('battery on'); batt.res = value(a, 'O', 0, 200); return;
      case 'SOUR:BATT:CUT': if (batt.state) throw conflict('battery on'); batt.cut = value(a, 'V', 0, 15); return;
      case 'SOUR:BATT:SPE': { const v = value(a, '', 1, 100); if (![1, 10, 100].includes(v)) throw range(); batt.spe = v; return; }
      case 'SOUR:BATT:EMPT': batt.empt = choice(a, ['OFF', 'HOLD']); return;
      case 'SOUR:BATT:STAT': {
        const w = choice(a, ['OFF', 'ON', 'PAUSe']);
        if (w === 'OFF') { if (batt.state) st.volt = Math.min(st.volt, batt.set); batt.state = 0; return; }
        if (!batt.curve) throw conflict('set the curve first');
        if (sq.on) throw conflict('sequence on');
        if (w === 'PAUS') { if (!batt.state) throw conflict('battery off'); batt.state = 2; return; }
        if (batt.soc <= 0) throw conflict('battery empty');
        if (!batt.state) { const v = ocvAt(batt.curve, batt.soc); if (st.disc) throw conflict('discharge on'); if (v > st.vmax) throw conflict('over the voltage ceiling'); if (v > st.ovp) throw conflict('over the over-voltage limit'); }
        if (batt.state === 0 || batt.state === 3) { batt.used = 0; batt.drop = 0; }
        batt.state = 1; batt.set = ocvAt(batt.curve, batt.soc); return;
      }
      case 'SOUR:SEQ:CLE': none(a); sq.steps = []; sq.on = false; return;
      case 'SOUR:SEQ:ADD': {
        const shape = choice(a.slice(0, 1), ['STEP', 'RAMP', 'HOLD', 'SIN', 'SQU']);
        if (a.length !== 6) throw err(a.length < 6 ? -109 : -108);
        const [v, i, ramp, hold, stop] = a.slice(1).map((x, k) => number(x, (['V', 'A', 'S', 'S', 'A'] as const)[k]));
        if (v > st.vmax || !i || i > st.imax || ramp > 36000 || hold > 36000 || stop > 3.3 || (/^S[IQ]/.test(shape) && (ramp < 1e-3 || !hold))) throw range();
        if (sq.steps.length >= 256) throw conflict('256 steps at most');
        sq.steps.push({ shape, v, a: i, ramp, hold, stop }); return;
      }
      case 'SOUR:SEQ:REP': sq.rep = value(a, '', 1, 10000); return;
      case 'SOUR:SEQ:STAT': {
        if (!onOff(a)) { if (sq.on) st.volt = sq.v; sq.on = false; return; }
        if (!sq.steps.length) throw conflict('no steps');
        if (batt.state) throw conflict('battery on');
        if (st.disc) throw conflict('discharge on');
        if (sq.steps.some(x => x.v > st.ovp)) throw conflict('a step is over the over-voltage limit');
        Object.assign(sq, { on: true, step: 0, run: 1, t: 0, total: 0, from: st.outp ? st.volt : 0, v: st.outp ? st.volt : 0, a: sq.steps[0].a });
        return;
      }
      case 'CAL:POIN': {
        const item = (a[0] ?? '').toLowerCase(), pt = Number(a[1]);
        if (!['vset', 'ldo', 'ads0', 'ads1', 'low', 'mid', 'high', 'iset'].includes(item)) throw err(-224);
        if (!(pt >= 1 && pt <= (item === 'iset' ? 5 : 2))) throw range();
        if (!st.outp) throw conflict('turn the output on first');
        if (a.length === 2) { Object.assign(cal, { state: 1, item, point: pt, micro: 0, ready: performance.now() + 600 }); return; }
        if (cal.state !== 2 || cal.item !== item || cal.point !== pt) throw conflict('take this point first');
        const last = pt === (item === 'iset' ? 5 : 2) || item.startsWith('ads');
        cal.state = last ? 0 : 3; if (last) cal.unsaved = true; return;
      }
      case 'CAL:SAVE': if (!cal.unsaved) throw conflict('nothing to save'); Object.assign(cal, { unsaved: false, state: 0, item: 'none', point: 0 }); return;
      case 'CAL:ABOR': Object.assign(cal, { unsaved: false, state: 0, item: 'none', point: 0, micro: 0 }); return;
      case 'SYST:REC': recMark = onOff(a) ? '1' : '0'; return;
      case 'SYST:PAN:BRIG': st.brig = value(a, '', 0, 100, 100); return;
      case 'SYST:PAN:STAR': if (choice(a, ['HOME', 'GRAPH']) === 'GRAPH') throw conflict('no graph screen yet'); st.start = 'HOME'; return;
      case 'SYST:TIME': case 'SYST:DATE': {
        const d = new Date(Date.now() + st.clockOff), v = a.map(x => number(x, ''));
        if (v.length !== 3) throw err(v.length < 3 ? -109 : -108);
        if (key === 'SYST:TIME' ? v[0] > 23 || v[1] > 59 || v[2] > 59 : v[0] < 2020 || v[0] > 2099 || !v[1] || v[1] > 12 || !v[2] || v[2] > 31) throw range();
        if (key === 'SYST:TIME') d.setHours(v[0], v[1], v[2]); else d.setFullYear(v[0], v[1] - 1, v[2]);
        st.clockOff = d.getTime() - Date.now(); return;
      }
      case 'MMEM:LOG': { const on = onOff(a); if (on && !st.card) throw conflict('no card'); st.log = on; return; }
      case 'MMEM:LOG:INT': st.logInt = value(a, 'S', 0.001, 3600); return;
      case 'SYST:COMM:LAN:DHCP': st.dhcp = onOff(a); return;
      case 'SYST:COMM:LAN:ADDR': case 'SYST:COMM:LAN:MASK': {
        const mask = key.endsWith('MASK'), v = address(a, mask);
        if (mask && st.dhcp) throw conflict('turn DHCP off first');
        if (mask) st.mask = v; else { st.addr = v; st.dhcp = false; } return;
      }
      case 'TRIG:PORT': st.trig = choice(a, ['OFF', 'IN', 'OUT']); st.trigIn = 0; return;
      case 'TRIG:ACT': st.trigAct = choice(a, ['NONE', 'ON', 'OFF', 'SEQ']); return;
      case 'TRIG:WHEN': st.trigWhen = choice(a, ['BUS', 'ON', 'OFF', 'LIM', 'STEP', 'FAUL']); return;
      case 'TRIG:EDGE': st.edge = choice(a, ['RISE', 'FALL']); return;
      case 'TRIG:PULS': {
        if (a.length !== 2) throw err(a.length < 2 ? -109 : -108);
        const d = value([a[0]], 'S', 0, 0.1), w = value([a[1]], 'S', 3e-6, 0.1); st.pulsD = d; st.pulsW = w; return;
      }
      default: throw undef();
    }
  }

  return {
    kind: 'demo', id: 0,
    where: 'Demo', takes: driver === 'raw',
    async scpi(line) {
      const cmds = parseLine(line), answers: string[] = [];
      let first: ScpiError | null = null, asked = false;
      // A second page: a line with anything but questions is dropped whole.
      if (driver === '2' && cmds.some(c => !c.query)) throw err(-203);
      for (const c of cmds) {
        try {
          if (c.query) asked = true;
          const key = c.key;
          if (!key || (known && !known.has(key)) || (!full && NOT_YET.test(key))) throw undef();
          if (c.query) answers.push(query(key, c.args)); else { set(c, key); if (!key.startsWith('*')) changes++; }
        } catch (e) { if (!(e instanceof ScpiError)) throw e; first ??= e; errors.push(e); }
      }
      // A query that fails gives no answer; a command that fails leaves its error.
      if (asked ? !answers.length : !!first) { errors.length = 0; throw first ?? undef(); }
      return answers.join(';');
    },
    onStream(cb) { subs.add(cb); return () => subs.delete(cb); },
    close() { clearInterval(timer); subs.clear(); },
  };
}
