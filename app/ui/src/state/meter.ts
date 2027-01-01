// The connected multimeter: what the user picked, kept for the next time, and readings taken only when it stands still.
import { signal } from '@preact/signals';
import { byCommand, cleanCfg, lines, type MeterCfg } from './metersets.ts';
import { openHelper, openSerial, type Wire } from './meterwire.ts';
import { parseReading, stillOf, type At, type Kind, type Reading, type Still } from './meterread.ts';

const KEY = 'pa.meter';
const load = () => { try { return cleanCfg(JSON.parse(localStorage.getItem(KEY) ?? 'null')); } catch { return cleanCfg(null); } };
export const meterCfg = signal<MeterCfg>(load());
export function setCfg(c: MeterCfg) { meterCfg.value = c; try { localStorage.setItem(KEY, JSON.stringify(c)); } catch { /* this session only */ } }

/** A reading in words a user can act on. */
export class MeterTrouble extends Error {}
const WRONG = (k: Kind) => (k === 'V' ? 'Turn the meter to DC volts.' : 'Turn the meter to DC amps.');
export function troubleOf(raw: string, r: Reading | null, kind: Kind): string | null {
  if (!raw.trim()) return 'The meter does not answer.';
  if (!r) return `Not a reading: ${raw.trim().slice(0, 40)}`;
  if (r.over) return 'Over range. Set the meter to a higher range.';
  if (r.ac) return 'The meter is on AC. Set it to DC.';
  if (r.unit === 'other' || (r.unit && r.unit !== kind)) return WRONG(kind);
  return null;
}

export interface Meter {
  /** The function is set by command, so volts and amps follow each other without the user. */
  auto: boolean;
  /** The largest current that comes: a meter with fixed ranges takes the one that holds it. */
  span(amps: number): void;
  one(kind: Kind): Promise<{ raw: string; reading: Reading | null }>;
  /** Readings until the meter stands still, at least `least` seconds of them. Each one is told. */
  steady(kind: Kind, o: { least?: number; most?: number; seen?: (s: Still) => void; stop?: () => boolean }): Promise<Still>;
  close(): Promise<void>;
}
const pause = (s: number) => new Promise<void>(r => setTimeout(r, s * 1000));

export function meterOn(wire: Wire, c: MeterCfg, now = () => performance.now() / 1000): Meter {
  let kind: Kind | null = null, ready = false, most = 3, ranged = 0;
  const auto = byCommand(c), talks = !lines(c.read).length;
  // A moment after each line: a slow serial port loses the next one.
  const tell = async (s: string) => { for (const l of lines(s)) { const q = l.endsWith('?'); if (q && !(await wire.ask(l, true, 10)).trim()) throw new MeterTrouble('The meter does not answer.'); if (!q) { await wire.ask(l, false); await pause(0.05); } } };
  async function set(k: Kind) {
    if (!ready) { await tell(c.init); ready = true; }
    const fixed = k === 'A' && c.amps.includes('{A}');
    if (kind === k && (!fixed || ranged === most)) return;
    const say = k === 'V' ? c.volts : c.amps.replaceAll('{A}', String(most)), first = kind !== null || say !== '';
    await tell(say);
    kind = k; if (fixed) ranged = most;
    // The first reading after a change may be half old.
    if (first) { await pause(0.3); await get(); }
  }
  async function get(): Promise<string> {
    if (talks) { const l = await wire.listen(3); return l.filter(x => parseReading(x)).pop() ?? l.pop() ?? ''; }
    const ask = lines(c.read);
    for (const l of ask.slice(0, -1)) await wire.ask(l, false);
    return wire.ask(ask[ask.length - 1], true, 6);
  }
  return {
    auto,
    span(a) { most = Number(Math.min(3, Math.max(1e-3, a)).toPrecision(2)); },
    async one(k) { await set(k); const raw = await get(); return { raw, reading: parseReading(raw) }; },
    async steady(k, { least = 1, most: longest = 40, seen, stop }) {
      await set(k);
      const t0 = now(), all: At[] = [];
      let bad = 0, said = '';
      for (;;) {
        if (stop?.()) throw new MeterTrouble('Stopped.');
        const raw = await get(), r = parseReading(raw), no = troubleOf(raw, r, k);
        if (no) {
          // One odd line is no fault yet, a dial on its way sends several.
          said = no;
          if (++bad >= 5 || now() - t0 > longest) throw new MeterTrouble(said);
          all.length = 0; continue;
        }
        bad = 0;
        all.push({ t: now() - t0, value: r!.value, step: r!.step });
        const s = stillOf(k, all); seen?.(s);
        if (s.still && now() - t0 >= least) return s;
        if (now() - t0 > longest) throw new MeterTrouble('The meter does not settle.');
      }
    },
    async close() { if (ready) await tell(c.end).catch(() => undefined); await wire.close(); },
  };
}

export const meter = signal<Meter | null>(null);
/** Every line both ways, for the Test button. */
export async function connectMeter(c = meterCfg.peek()): Promise<Meter> {
  await dropMeter();
  const m = meterOn(await (c.way === 'web' ? openSerial(c) : openHelper(c)), c);
  return meter.value = m;
}
export async function dropMeter() { const m = meter.peek(); meter.value = null; await m?.close().catch(() => undefined); }
