// Zero current: SENS:CURR:ZERO. Output off: the unit zeroes every range with the relay open (about 2 s, its
// SENS:CURR:ZERO? reads 1 until done, then 0 or 2,"why"). Output on: the current shown now becomes 0, not saved.
import { effect, signal } from '@preact/signals';
import { link, liveRows, nowS, readout } from './stream';
import { driftOf, keepZero, DRIFT_S, QUIET_S, SETTLE_S, type ZeroAt } from './zeromark';
import { unit, has, send, refresh, faultList, faultWhy, locked, zeroRef } from './unit';
import { showToast } from './ui';

export const zeroBusy = signal(false);
/** Longest the all-range zero may take before it is called failed. */
const ZERO_MAX_MS = 35_000;
/** Quick and full: this firmware has both. */
export const twoZeros = () => has('QZERO');
/** A full zero waits until the reading repeats: only with the output off. */
export const fullWhy = () => zeroWhy() || (unit.value.output !== false ? 'Turn the output off first.' : '');

/** The zero the readings stand on, null when there is none for this voltage and range. */
export const zeroAt = signal<ZeroAt | null>(null);
/** Reading with the output off, when it is over 10 nA. */
export const zeroDrift = signal<number | null>(null);
/** True for 5 s after the set voltage changed or the output came on. */
export const settling = signal(false);
let quietFrom = 0, lastV: number | null | undefined, lastOut: boolean | null | undefined, lastLink: unknown = null, settleT = 0 as unknown as ReturnType<typeof setTimeout>;
effect(() => {
  const l = link.value, { setV, output } = unit.value, range = readout.value.range;
  if (l !== lastLink) { lastLink = l; lastV = undefined; lastOut = undefined; zeroAt.value = null; zeroDrift.value = null; settling.value = false; clearTimeout(settleT); }
  if (!l || setV === null || output === null) return;
  const moved = lastV !== undefined && (setV !== lastV || output !== lastOut);
  if (lastV === undefined || moved) { quietFrom = Date.now(); zeroDrift.value = null; }
  if (moved && output) { settling.value = true; clearTimeout(settleT); settleT = setTimeout(() => { settling.value = false; }, SETTLE_S * 1000); }
  lastV = setV; lastOut = output;
  const z = zeroAt.peek(), k = keepZero(z, { v: setV, range });
  if (k !== z) zeroAt.value = k;
});
setInterval(() => {
  if (!link.peek()) return;
  const quiet = unit.peek().output === false && !zeroBusy.peek() && Date.now() - quietFrom > QUIET_S * 1000, end = nowS();
  const d = quiet ? driftOf(liveRows(end - DRIFT_S, end), readout.peek().range) : null;
  if (d !== zeroDrift.peek()) zeroDrift.value = d;
}, 1000);

export const canZero = () => !locked.value && !faultList.value.length && !zeroBusy.value;
export const zeroWhy = () => (!link.value ? 'No instrument. Connect first.' : locked.value ?? (faultList.value.length ? faultWhy() : zeroBusy.value ? 'Zeroing.' : ''));

/** The current shown is against a reference: the next press takes it away. */
export const zeroed = () => has('UNZERO') && unit.value.output === true && zeroRef.value;
export async function zeroUndo(): Promise<void> {
  if (!link.value || !canZero()) return;
  zeroBusy.value = true;
  try { if (await send('SENS:CURR:ZERO:CLE')) { zeroAt.value = null; showToast('Zero undone.', 2000, { kind: 'ok' }); } } finally { zeroBusy.value = false; }
}
/** Button and key. */
export const zeroPress = () => void (zeroed() ? zeroUndo() : zeroCurrent());

/** What the button does: false fast, true full. Kept. */
export const zeroFull = signal((() => { try { return localStorage.getItem('pa.zeroFull') === '1'; } catch { return false; } })());
export function setZeroFull(on: boolean) { zeroFull.value = on; try { localStorage.setItem('pa.zeroFull', on ? '1' : '0'); } catch { /* not kept */ } }
/** Full now: chosen, and the output is off. */
export const fullNow = () => twoZeros() && zeroFull.value && unit.value.output === false;

/** True when every range was zeroed. */
export async function zeroCurrent(full = fullNow()): Promise<boolean> {
  const l = link.value;
  if (!l || !canZero()) return false;
  const outOn = unit.value.output === true;
  zeroBusy.value = true;
  try {
    if (!(await send(full ? 'SENS:CURR:ZERO:FULL' : 'SENS:CURR:ZERO'))) return false;
    if (outOn) {
      // The unit goes through High, Mid and Low: 1.2 s (firmware with CURCAL; older ones are done at once).
      for (const t0 = Date.now(); has('CURCAL') && Date.now() - t0 < 5000;) {
        await new Promise(res => setTimeout(res, 100));
        if (link.value !== l) return false;
        if ((await l.scpi('SENS:CURR:ZERO?')).trim() !== '1') break;
      }
      await refresh();
      if (has('UNZERO') && !zeroRef.value) { showToast('Not zeroed. Try again.', 5000, { kind: 'error' }); return false; }
      zeroAt.value = { at: Date.now(), v: unit.peek().setV, range: null };
      showToast(has('CURCAL') ? 'Current zeroed in all ranges. Not saved.' : 'Current zeroed. Not saved.', 2500, { kind: 'ok' });
      return false;
    }
    showToast('Zeroing all ranges.', 2500);
    const t0 = Date.now();
    let r = '1';
    while (r === '1') {
      await new Promise(res => setTimeout(res, 100));
      if (link.value !== l) return false;
      r = (await l.scpi('SENS:CURR:ZERO?')).trim();
      if (r === '1' && Date.now() - t0 > ZERO_MAX_MS) { showToast('Zero did not finish.', 6000, { kind: 'error' }); return false; }
    }
    await refresh();
    // 0: done; 2,"why": it stopped (output came on, no reading, zero too far off)
    if (r === '0') { zeroAt.value = { at: Date.now(), v: unit.peek().setV, range: null }; quietFrom = Date.now(); }
    if (r === '0') showToast('All ranges zeroed.', 2500, { kind: 'ok' });
    else showToast(`Zero stopped: ${r.replace(/^2,"?|"$/g, '') || 'unknown'}.`, 6000, { kind: 'error' });
    return r === '0';
  } catch (e) {
    showToast(`Zero failed: ${(e as Error).message}`, 6000, { kind: 'error' });
    return false;
  } finally {
    zeroBusy.value = false;
  }
}
