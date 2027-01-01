// The one limit check: every link is wrapped here (link/index.ts), so the console, the controls and anything added
// later pass the same device limits (state/limits.ts). A refused line never reaches the unit.
import type { Link } from './types';
import { scanLine, checkScan, checkValue, maxOf, LimitError, type LimitKind, type Scan } from '../state/limits.ts';
import { parseNum, argList } from '../state/scpi.ts';
import { stepsHeld } from '../state/seqheld.ts';
import { drivenElsewhere, drivenRefusal, viewOnly, viewRefusal } from '../state/viewonly.ts';

const unread = (k: LimitKind) => new LimitError({ k, text: 'Cannot read the setting. Refused by the device limit.' });

export function guardLink(l: Link): Link {
  // Highest voltage and current of the sequence steps sent since the last clear; null: not known.
  let steps: { V: number; I: number } | null = null;

  /** The steps of the unit's sequence, where the line did not set them itself. */
  async function checkSteps(v: boolean, i: boolean) {
    for (const k of ['V', 'I'] as const) {
      if (maxOf(k) === null || (k === 'V' ? v : i)) continue;
      steps ??= await stepsHeld(q => l.scpi(q).catch(() => null));
      if (!steps) throw new LimitError({ k, text: 'Send the sequence steps again. The device limit must check them.' });
      const r = checkValue(k, steps[k]); if (r) throw new LimitError(r);
    }
  }

  /** What the unit already holds must be under the limits before anything switches on. */
  async function checkHeld(s: Scan) {
    for (const o of s.on) {
      const need = async (k: LimitKind, q: string) => {
        if (maxOf(k) === null) return;
        let a: string;
        try { a = await l.scpi(q); } catch { throw unread(k); }
        for (const x of argList(a)) {
          const v = parseNum(x);
          if (v === null) throw unread(k);
          const r = checkValue(k, v); if (r) throw new LimitError(r);
        }
      };
      if (o.what === 'seq') { await checkSteps(o.v, o.i); continue; }
      if (!o.v) await need('V', o.what === 'batt' ? 'SOUR:BATT:CURV?' : 'VOLT?');
      if (!o.i) await need('I', 'CURR:LIM?');
      // A sequence that waits for the output starts with it. Older firmware has none and does not know the question.
      if (o.what === 'out' && (maxOf('V') !== null || maxOf('I') !== null) && /^[12]\b/.test(await l.scpi('SOUR:SEQ?').catch(() => ''))) await checkSteps(false, false);
    }
  }

  return {
    kind: l.kind,
    where: l.where,
    id: l.id,
    kept: l.kept,
    takes: l.takes,
    async scpi(line) {
      const no = viewOnly.value ? viewRefusal(line) : drivenElsewhere.value ? drivenRefusal(line) : null;
      if (no) throw new Error(no);
      const s = scanLine(line);
      const over = checkScan(s);
      if (over) throw new LimitError(over);
      if (s.on.length) await checkHeld(s);
      let answer: string;
      // Refused half way or no answer: the unit may have taken some of its steps.
      try { answer = await l.scpi(line); } catch (e) { if (s.seqClear || s.sets.some(x => x.step)) steps = null; throw e; }
      if (s.seqClear) steps = { V: 0, I: 0 };
      for (const x of s.sets) if (x.step && steps) steps = { ...steps, [x.k]: Math.max(steps[x.k], x.v ?? Infinity) };
      return answer;
    },
    onStream: cb => l.onStream(cb),
    onChange: cb => l.onChange?.(cb),
    close: () => l.close(),
  };
}
