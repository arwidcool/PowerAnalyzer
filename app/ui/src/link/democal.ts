// The demo unit's guided calibration: CAL:GUID as the firmware has it, on a made-up unit that is a little off.
// What is asked to be connected counts as connected. ?calfault=SHORT,NOLOAD,...: what the unit finds, once each.
// VAL takes the demo's own true values: `demoTrue()` is what a perfect meter on it would show.
import { conflict, err } from './demoparse.ts';
import { crc32 } from '../state/calfile.ts';

type Part = 'VOLT' | 'FINE' | 'ZERO' | 'LOW' | 'MID' | 'HIGH' | 'LIM';
type Set = 'FEW' | 'MANY' | 'CHEC';
interface Pt { st: number; v: number; a: number; m: number; mv: number; before: number; after: number }
const VOLTS: Record<Set, number[]> = {
  FEW: [0.1, 0.5, 1, 2.5, 5, 7.5, 10, 12, 13.5, 15],
  MANY: [0.05, 0.1, 0.2, 0.3, 0.5, 0.75, 1, 1.5, 2, 2.5, 3.3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 12.5, 13, 13.5, 14.2, 15],
  CHEC: [0.15, 1.8, 6.5, 11.5, 14.5],
};
const AMPS: Record<Set, number[]> = { FEW: [0.15, 0.9], MANY: [0.1, 0.35, 0.65, 0.95], CHEC: [0.5] };
const FULL: Record<'LOW' | 'MID' | 'HIGH', number> = { LOW: 380e-6, MID: 38e-3, HIGH: 2.8 };
/** Of the made-up unit, before: volts off by gain, offset and a bend near the top, amps by gain and offset. */
const offV = (v: number) => 0.0009 * v + 0.0014 + 0.0015 * Math.max(0, v - 12);
const offA = (p: Part, a: number) => (p === 'LOW' ? 0.004 * a + 90e-9 : p === 'MID' ? -0.0025 * a + 4e-6 : 0.006 * a + 350e-6);

let now: { v: number; a: number } = { v: 0, a: 0 };
/** What a perfect meter on the demo unit would show now. */
export const demoTrue = () => now;
/** Where the dial of the pretend meter stands, for a meter that opens its amps path on volts (?calfault=OPEN). */
let dial: 'V' | 'A' | null = null;
export const demoDial = (d: 'V' | 'A' | null) => { dial = d; };

export class DemoGuide {
  private s = 'IDLE'; private part: Part | 'NONE' = 'NONE'; private set: Set = 'FEW';
  private pts: Pt[] = []; private n = 0; private note = 'NONE'; private till = 0; private stillAt = 0; private unsaved = false;
  private ohm = 0; private watt = 0; private own = false; private openTill = 0; private opens = false; private sure: number | null = null;
  private done = new Set<string>(); private faults: string[]; private data = ''; private kept = ''; private coming: string[] = [];
  private outp: (on: boolean) => void; private clock: () => number; private speed: number;
  constructor(q: string, outp: (on: boolean) => void, clock = () => performance.now() / 1000) {
    this.outp = outp; this.clock = clock;
    this.faults = (/[?&]calfault=([A-Z,]+)/.exec(q)?.[1] ?? '').split(',').filter(Boolean);
    this.speed = Number(/[?&]calspeed=([\d.]+)/.exec(q)?.[1] ?? 1);
    this.opens = this.is('OPEN');
    let x = 7; for (let i = 0; i < 1663; i++) { x = (x * 16807) % 2147483647; this.data += (x & 255).toString(16).padStart(2, '0'); }
    this.kept = this.data;
  }
  private err = (p: Part, x: number) => { const on = this.done.has(p === 'FINE' ? 'VOLT' : p), k = Math.sin(x * 977) * (p === 'VOLT' ? 45e-6 : Math.abs(x) * 9e-5 + 2e-9); return on ? k : p === 'VOLT' ? offV(x) : offA(p, x); };
  private is = (f: string) => { const i = this.faults.indexOf(f); if (i < 0) return false; this.faults.splice(i, 1); return true; };
  private wait(s: number) { this.till = this.clock() + s / this.speed; }
  private idle(note: string) { this.s = 'IDLE'; this.part = 'NONE'; this.note = note; this.outp(false); now = { v: 0, a: 0 }; this.pts = []; this.n = 0; }
  private wire(note: string) { this.s = 'WIRE'; this.note = note; this.outp(false); now = { v: 0, a: 0 }; }

  private makePoints() {
    const p = this.part as 'LOW' | 'MID' | 'HIGH', zero = { st: 0, m: 0, mv: 0, before: 0, after: 0 };
    if (this.part === 'VOLT') this.pts = VOLTS[this.set].map(v => ({ ...zero, v, a: 0 }));
    else {
      const r = this.ohm || 2, top = this.ohm ? Math.min(FULL[p], Math.sqrt(this.watt * 0.9 / r), 14.5 / r) : Math.min(FULL[p], this.watt / 5);
      this.pts = AMPS[this.set].map(f => ({ ...zero, v: this.ohm ? f * top * r : 5, a: f * top }));
    }
    for (const x of this.pts) { x.before = (this.part === 'VOLT' ? x.v : x.a) + this.err(this.part as Part, this.part === 'VOLT' ? x.v : x.a); }
  }
  private go(n: number) {
    while (n < this.pts.length && this.pts[n].st >= 2) n++;
    this.n = n; this.sure = null;
    if (n >= this.pts.length) { this.s = 'DONE'; this.note = 'NONE'; this.outp(false); now = { v: 0, a: 0 }; return; }
    this.outp(true); this.note = 'NONE';
    if (!this.ohm && this.part !== 'VOLT') { this.s = 'SET'; this.wait(4); } else { this.s = 'MOVE'; this.wait(1.6); }
  }
  private at() { const x = this.pts[this.n]; now = { v: x.v - offV(x.v) * (this.done.has('VOLT') ? 0 : 1), a: x.a * (1 + 0.002 * Math.sin(this.n + 1)) }; this.stillAt = this.clock(); }
  private step() {
    const late = this.clock() >= this.till;
    if (this.s === 'SET' && late) { this.s = 'MOVE'; this.wait(1.2); }
    else if (this.s === 'MOVE' && late) {
      if (this.is('TURNEDOFF')) return this.idle('TURNEDOFF');
      if (this.is('NOTSETTLED')) return this.idle('NOTSETTLED');
      this.s = 'READ'; this.at();
    } else if (this.s === 'RUN' && late) {
      if (this.part === 'LOW') { this.own = true; this.wire('ON'); } else { this.s = 'DONE'; this.note = 'NONE'; this.outp(false); now = { v: 0, a: 0 }; }
    } else if (this.s === 'SAVE' && late) { this.unsaved = false; this.kept = this.data; this.idle(this.is('SAVEFAILED') ? 'SAVEFAILED' : 'SAVED'); }
    const load = this.part === 'LOW' || this.part === 'MID' || this.part === 'HIGH', live = this.s === 'TEST' || this.s === 'READ';
    if (this.opens && dial && load && live) { if (dial === 'V') { this.note = 'OPEN'; this.openTill = Infinity; } else this.openTill = 0; }
    // No dial to see: open for a moment at the first point.
    else if (this.opens && load && this.s === 'READ') { this.opens = false; this.note = 'OPEN'; this.openTill = this.clock() + 4; }
    if ((this.s === 'TEST' || this.s === 'READ') && this.note === 'OPEN' && this.clock() > this.openTill) { this.note = 'NONE'; this.at2(); }
  }
  private at2() { if (this.s === 'READ') this.at(); else this.test(); }
  private test() { const r = this.ohm || 50, a = this.part === 'LOW' ? 50e-6 : this.part === 'MID' ? 4e-3 : 0.05; now = { v: Math.min(1, a * r), a }; this.stillAt = this.clock(); }

  query(key: string, args: string): string {
    this.step();
    const f = (v: number, d: number) => String(+v.toFixed(d));
    if (key === 'CAL:GUID:STAT') {
      const x = this.pts[this.n], live = this.s === 'TEST' || this.s === 'READ', p = this.part as Part;
      const uv = live ? now.v + this.err('VOLT', now.v) : 0, ua = live && p !== 'VOLT' && this.note !== 'OPEN' ? now.a + this.err(p, now.a) : 0;
      const left = this.s === 'RUN' ? (this.till - this.clock()) * this.speed * (this.part === 'LOW' ? 1 : 30) : Math.max(0, this.till - this.clock());
      return [this.s, this.part, this.pts.length && this.s !== 'WIRE' ? Math.min(this.n + 1, this.pts.length) : 0, this.s === 'WIRE' ? (this.part === 'VOLT' ? this.pts.length : 0) : this.pts.length,
        this.pts.filter(y => y.st > 2).length, x ? f(x.v, 4) : 0, x ? f(x.a, 7) : 0, f(uv, 6), ua.toFixed(9), this.s === 'MOVE' || this.s === 'RUN' ? Math.ceil(left) : 0,
        live ? Math.min(10, Math.floor(this.clock() - this.stillAt)) : 0, this.unsaved ? 1 : 0, this.note].join(',');
    }
    if (key === 'CAL:GUID:POIN') {
      const x = this.pts[Number(args) - 1]; if (!x) throw err(-222);
      return [x.st, f(x.v, 4), f(x.a, 7), +x.m.toPrecision(9), +x.mv.toPrecision(9), +x.before.toPrecision(9), +x.after.toPrecision(9)].join(',');
    }
    // Of the demo only: what a perfect meter on it shows. The demo runs in a worker, where no page can look.
    if (args.toUpperCase() === 'METER') return `${now.v},${now.a}`;
    const n = Number(args), bytes = this.data.length / 2, blocks = Math.ceil(this.data.length / 512);
    if (!(n >= 0 && n <= blocks)) throw err(-222);
    return n === 0 ? `"PACAL1",1A2B3C4D5E6F7788,${blocks},${bytes},${crc32(this.data)}` : `"${this.data.slice((n - 1) * 512, n * 512)}"`;
  }

  command(key: string, a: string[]) {
    this.step();
    const live = this.s === 'TEST' || this.s === 'READ';
    switch (key) {
      case 'CAL:GUID:STAR': {
        const p = (a[0] ?? '').toUpperCase() as Part, s = (a[1] ?? '').toUpperCase() as Set;
        if (!['VOLT', 'FINE', 'ZERO', 'LOW', 'MID', 'HIGH', 'LIM'].includes(p) || !(s in VOLTS)) throw err(-224);
        const load = p === 'LOW' || p === 'MID' || p === 'HIGH' || p === 'LIM';
        const ohm = Number(a[2] ?? 0), watt = Number(a[3] ?? 0);
        if (load && !(watt > 0)) throw err(-109);
        if ((p === 'LOW' || p === 'LIM') && !ohm) throw conflict('use a resistor');
        if (p !== 'LOW') this.own = false;
        Object.assign(this, { part: p, set: s, ohm, watt, n: 0, pts: [], sure: null });
        if (load && p !== 'LIM' || p === 'VOLT') this.makePoints();
        this.wire(load && (p !== 'LOW' || this.own) ? 'ON' : 'OFF');
        return;
      }
      case 'CAL:GUID:NEXT': {
        if (this.s !== 'WIRE') throw conflict('not now');
        const load = this.part !== 'VOLT' && this.part !== 'FINE' && this.part !== 'ZERO' && !(this.part === 'LOW' && !this.own);
        const found = load ? ['SHORT', 'NOLOAD', 'STRONG', 'WEAK'].find(this.is) : ['SHORTV', 'LOADON'].find(this.is);
        if (found) return this.wire(found === 'SHORTV' ? 'SHORT' : found);
        this.outp(true); this.note = 'NONE';
        if (this.part === 'VOLT') return this.go(0);
        if (this.part === 'LOW' && !this.own) { this.s = 'RUN'; this.wait(3); return; }
        if (this.part === 'ZERO' || this.part === 'FINE' || this.part === 'LIM') { this.s = 'RUN'; this.wait(this.part === 'ZERO' ? 8 : this.part === 'FINE' ? 6 : 4); return; }
        if (this.set === 'CHEC') return this.go(0);
        this.s = 'TEST'; this.test();
        return;
      }
      case 'CAL:GUID:TAKE': if (!live) throw conflict('not now'); this.stillAt = this.clock(); return;
      case 'CAL:GUID:VAL': {
        if (!live) throw conflict('not still yet');
        const m = Number(a[0]), mv = Number(a[1] ?? 0), volt = this.part === 'VOLT', want = volt ? now.v : now.a;
        if (a[0] === '' || !isFinite(m) || !isFinite(mv)) throw err(-104);
        const room = volt ? 0.1 + 0.03 * want : 0.1 * want + 5e-6;
        if (Math.abs(m - want) > room) {
          if (m < 0 && Math.abs(m + want) < room) throw conflict('negative');
          if (Math.abs(m) < want * 0.01) throw conflict('nothing measured');
          if ([1e3, 1e-3].some(k => Math.abs(m * k - want) < want * 0.1)) throw conflict('a thousand times off');
          throw conflict('too far off');
        }
        if (mv && Math.abs(mv - now.v) > 0.1 + now.v * 0.05) throw conflict('volts too far off');
        if (Math.abs(m - want) > room * 0.1 && this.sure !== m) { this.sure = m; throw conflict('sure?'); }
        if (this.s === 'TEST') return this.go(0);
        const x = this.pts[this.n];
        Object.assign(x, { st: 1, m, mv, before: m + this.err2(volt ? 'VOLT' : this.part as Part, m, false) });
        return this.go(this.n + 1);
      }
      case 'CAL:GUID:SKIP': if (this.s !== 'READ' && this.s !== 'SET' && this.s !== 'MOVE') throw conflict('not now'); this.pts[this.n].st = 2; return this.go(this.n + 1);
      case 'CAL:GUID:BACK': {
        if (!live || this.n < 1) throw conflict('not now');
        this.pts[this.n - 1].st = 0; return this.go(this.n - 1);
      }
      case 'CAL:GUID:APPL': {
        if (this.s !== 'DONE') throw conflict('not now');
        const p = this.part as Part, pts = this.pts;
        if (this.set !== 'CHEC') { this.done.add(p); this.unsaved = true; this.data = this.data.slice(2) + '5A'; }
        for (const x of pts) if (x.st === 1) x.after = x.m + this.err2(p, x.m, true);
        this.s = 'IDLE'; this.note = 'APPLIED'; return;
      }
      case 'CAL:GUID:SAVE': if (!this.unsaved) throw conflict('nothing to save'); this.s = 'SAVE'; this.wait(1); return;
      case 'CAL:GUID:ABOR': this.done.clear(); this.unsaved = false; this.data = this.kept; return this.idle('ABORTED');
      case 'CAL:GUID:DATA': {
        const n = Number(a[0]);
        if (this.s !== 'IDLE') throw conflict('calibrating');
        if (n > 0) { if (n !== 1 && n !== this.coming.length + 1) throw conflict('order'); if (n === 1) this.coming = []; this.coming.push(a[1].replace(/"/g, '')); return; }
        const d = this.coming.join('');
        if (a[1] !== '1A2B3C4D5E6F7788') throw conflict('another unit');
        if (Number(a[2]) !== this.data.length / 2) throw conflict('other firmware');
        if (crc32(d) !== a[3]) throw conflict('damaged');
        this.data = d; this.done.clear(); this.unsaved = true; this.note = 'RESTORED'; return;
      }
    }
    throw err(-113);
  }
  private err2(p: Part, x: number, after: boolean) { const was = new Set(this.done); if (!after) this.done.delete(p); const e = this.err(p, x); this.done = was; return e; }
}
