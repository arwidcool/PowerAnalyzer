// The steps the unit holds, read for the device limit: a pulse or the output key starts them with nothing sent by the app.
export interface StepTop { V: number; I: number }
const MOST = 256;
/** Highest voltage and current limit of the unit's steps, zero with none. Null: they could not be read. `ask`: null for no answer. */
export async function stepsHeld(ask: (q: string) => Promise<string | null>): Promise<StepTop | null> {
  const top = { V: 0, I: 0 };
  for (let n = 1; n <= MOST; n++) {
    // A number past the last step gives no answer of its own. *OPC? always gives one, so a lost link is not taken for the end.
    const m = /^(?:([^;]*);)?1;(-?\d+),/.exec((await ask(`SOUR:SEQ:ADD? ${n};*OPC?;SYST:ERR?`)) ?? '');
    if (!m) return null;
    if (m[1] === undefined) return m[2] === '-222' ? top : null;
    const [, v, i] = m[1].split(',').map(Number);
    if (!isFinite(v) || !isFinite(i)) return null;
    top.V = Math.max(top.V, v); top.I = Math.max(top.I, i);
  }
  return top;
}
