// A made-up unit that holds sequence steps, as the firmware answers.
/** A unit with a sequence, as the firmware answers. */
export function unitWith(steps, more = {}) {
  const sent = [], held = { 'VOLT?': '3.300000', 'CURR:LIM?': '0.100000', 'SOUR:SEQ?': '0,0,0,0', ...more };
  const one = q => {
    const n = /^SOUR:SEQ:ADD\? (\d+)$/.exec(q)?.[1];
    if (n) return steps[n - 1] ?? null;
    if (q === '*OPC?') return '1';
    return q === 'SYST:ERR?' ? '0,"No error"' : held[q] ?? '';
  };
  return { sent, held, kind: 'demo', id: 7, where: 'x', onStream: () => () => {}, close() {}, async scpi(l) {
    if (!l.includes('?')) { sent.push(l); return ''; }
    const a = l.split(';').map(one), bad = a.indexOf(null);
    if (bad >= 0) { a.splice(bad, 1); const e = l.split(';').filter(q => q !== undefined).lastIndexOf('SYST:ERR?'); if (e >= 0) a[a.length - 1] = '-222,"Data out of range"'; }
    return a.join(';');
  } };
}
export const TWELVE = ['STEP,3.000000,0.100000,0.0000,1.0000,0.000000', 'STEP,12.000000,0.100000,0.0000,1.0000,0.000000'];
