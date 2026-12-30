// What the unit itself sent and received on the logic port, as decoded items with times (firmware DIG:TIME?, DIG:UART:TREAd?).
// The unit says at which sample a transfer began, the clock gives every byte its place. Pure.
import { K, LOGIC_SPS, type Proto, type SendSet } from './logicmath.ts';

const NACK = 4, N_FIRST = 128;
export interface Times { run: number; n: number; at: number[][] }
/** DIG:TIME?: run, how many transfers since the start, then four samples each, the newest first. */
export function readTimes(s: string): Times | null {
  const x = s.split(',').map(Number);
  if (x.length < 2 || x.some(v => !Number.isFinite(v)) || (x.length - 2) % 4) return null;
  return { run: x[0], n: x[1], at: Array.from({ length: (x.length - 2) / 4 }, (_, i) => x.slice(2 + i * 4, 6 + i * 4)) };
}
/** The transfers after `had`, oldest first. Null for one the unit no longer holds. */
export function newTimes(t: Times, had: number): (number[] | null)[] {
  const n = t.n < had ? t.n : t.n - had;
  return Array.from({ length: n }, (_, i) => t.at[n - 1 - i] ?? null);
}
export interface Timed { lost: number; bad: number; run: number; pieces: { n: number; at: number }[]; bytes: number[] }
/** DIG:UART:TREAd?: lost, wrong, run, pieces, bytes and end of each, the bytes in hex. */
export function readTimed(s: string): Timed {
  const p = s.trim().split(','), k = Number(p[3]), hex = p[4 + 2 * k];
  if (!Number.isInteger(k) || k < 0 || p.length !== 5 + 2 * k || !/^(?:[0-9a-f]{2})*$/i.test(hex)) throw new Error(`Bad answer: ${s.slice(0, 40)}`);
  const v = p.slice(0, 4 + 2 * k).map(Number);
  return { lost: v[0], bad: v[1], run: v[2], pieces: Array.from({ length: k }, (_, i) => ({ n: v[4 + 2 * i], at: v[5 + 2 * i] })), bytes: (hex.match(/../g) ?? []).map(x => parseInt(x, 16)) };
}

export type Set1 = Pick<SendSet, 'uart' | 'i2c' | 'spi'>;
export const uartBits = (u: SendSet['uart']) => 1 + u.bits + (u.parity === 'N' ? 0 : 1) + u.stop;
/** Bytes one after the other from sample `t0` on. */
const row = (b: ArrayLike<number>, t0: number, len: number, lane: number, err = 0): number[] => { const o: number[] = []; for (let i = 0; i < b.length; i++) o.push(t0 + i * len, t0 + (i + 1) * len, K.Data, lane, b[i], err); return o; };

/** Bytes that came by UART: each piece ends where the unit saw it, and does not begin before the one in front ended. */
export function gotItems(b: number[], pieces: { n: number; at: number }[], len: number, from = -Infinity): number[] {
  const o: number[] = []; let i = 0, end = from;
  for (const p of pieces) { const t0 = Math.max(end, p.at - p.n * len), l = Math.min(len, (Math.max(p.at, t0 + p.n * len) - t0) / p.n); o.push(...row(b.slice(i, i + p.n), t0, l, 1)); end = t0 + p.n * l; i += p.n; }
  return o;
}
/** One transfer. `at`: its four samples in the time of the stream, NaN for none. `hz`: the clock really set. */
export function sentItems(bus: Proto, at: number[], hz: number, set: Set1, sent: number[], got: number[] | null, addr = 0, failed = false): number[] {
  const bit = LOGIC_SPS / hz;
  if (bus === 'UART') return row(sent, at[0], uartBits(set.uart) * bit, 0);
  if (bus === 'SPI') {
    const o: number[] = [];
    sent.forEach((b, i) => { const a = at[0] + i * 8 * bit, z = a + 8 * bit, f = i ? 0 : N_FIRST; o.push(a, z, K.Data, 0, b, f); if (got && i < got.length) o.push(a, z, K.Data, 1, got[i], f); });
    return o;
  }
  const o: number[] = [], head = (t: number, kind: number, start: number, err = 0) => { o.push(t, t, start, 0, 0, 0, t + bit, t + 10 * bit, kind, 0, addr, err); return t + 10 * bit; };
  const read = !sent.length && !!got;
  let end = head(at[0], read ? K.AddrR : K.AddrW, K.Start, failed && isNaN(at[1]) && isNaN(at[3]) ? NACK : 0);
  if (!isNaN(at[1])) { o.push(...row(sent, at[1], 9 * bit, 0)); end = at[1] + sent.length * 9 * bit; }
  if (!isNaN(at[2])) end = head(Math.max(end, at[2]), K.AddrR, K.Restart);
  if (!isNaN(at[3]) && got) { o.push(...row(got, at[3], 9 * bit, 0)); end = at[3] + got.length * 9 * bit; }
  o.push(end, end + bit, K.Stop, 0, 0, 0);
  return o;
}
