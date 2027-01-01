// The settings of a recording as comment lines at the top of a CSV. Pure, tests/csvhead.test.mjs.
import type { CapHeader } from './capture';
import { startedOf } from './clocktext.ts';
import { offText, readOff } from './outlog.ts';
import { calText, rangeText } from './rechead.ts';

const KEY = 'pa.csvHead';
export const csvHeadOn = () => { try { return localStorage.getItem(KEY) !== '0'; } catch { return true; } };
export const setCsvHead = (on: boolean) => { try { localStorage.setItem(KEY, on ? '1' : '0'); } catch { /* this export only */ } };

/** "1 ms", as the block length was typed: exact, never rounded to three digits. */
export const blockText = (s: number) => (s < 1e-3 ? `${+(s * 1e6).toPrecision(9)} us` : s < 1 ? `${+(s * 1e3).toPrecision(9)} ms` : `${+s.toPrecision(9)} s`);
/** The block of a CSV a row at `t` belongs to, for blocks of `per` seconds from `t0` on. A row on the edge begins the next one, whatever its time was rounded to. */
export const blockAt = (t: number, t0: number, per: number) => Math.floor((t - t0) / per + 1e-4);
/** What the unit did not tell is "-". Plain letters: a table program may not read µ. `block`: seconds behind one line, 0 every sample. `seconds`: length of what is written. `plain`: exported without the correction. `load`: load only, uF on the output. `bare`: the unit sent no correction. */
export function csvSettings(h: CapHeader | null, rate: number, block: number, seconds = Infinity, plain = false, load: number | null = null, bare = false): string {
  const v = (x: number | null | undefined, u: string) => (typeof x === 'number' && isFinite(x) ? `${+x.toFixed(6)} ${u}` : '-');
  return ([['PowerAnalyzer', h?.version || '-'], ['Unit', h?.unit || '-'], ['Firmware', h?.firmware ?? '-'], ['Started', startedOf(h) ?? '-'],
    ['Set voltage', v(h?.setV, 'V')], ['Output', offText(readOff(h?.outOff), seconds)], ['Current limit', v(h?.limitA, 'A')], ['Range', rangeText(h)], ['Calibration', calText(h)],
    ['Correction', bare ? 'None' : plain ? 'Off, current as measured' : load === null ? 'On' : `On, load only${load ? `, ${load} uF on the output` : ''}`], ['Sample rate', `${rate} samples per second`], ['Averaging', block > 0 ? `Mean, min and max of ${blockText(block)}` : 'None']] as [string, string][])
    .map(([k, x]) => `# ${k}: ${x.replace(/[\r\n]+/g, ' ').replace(/[µμ]/g, 'u')}\n`).join('');
}
