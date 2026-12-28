// The settings file (mockup 20): the unit's settings as text, no calibration, clock or network address. Pure part,
// tests/settingsfile.test.mjs. Import plan: the output off, the set point down to what both the old and the new limits
// allow, then the limits, then the rest, then the set point.
export const SET_BASE = ['VOLT:PROT', 'SYST:RSEN', 'CURR:RANG:AUTO', 'CURR:RANG'];
/** Per command group of SYST:CAP?. */
export const SET_GROUPS: Record<string, string[]> = {
  RELAY: ['OUTP:REL', 'OUTP:DISC:AUTO', 'OUTP:DISC:TIME'],
  CHARGE1: ['OUTP:REL:CHAR'],
  PROT: ['VOLT:MAX', 'CURR:MAX', 'CURR:PROT', 'CURR:PROT:DEL', 'OUTP:PROT:SHOR', 'POW:LIM'],
  ARANGE: ['CURR:RANG:LOW', 'CURR:RANG:MID'],
  HIDE: ['CURR:HIDE'], ATLIMIT: ['CURR:LIM:MODE', 'CURR:LIM:DEL'], STARTZERO: ['CURR:ZERO:AUTO'],
  PANEL: ['SYST:PAN:BRIG', 'SYST:PAN:STAR'], CARD: ['MMEM:LOG', 'MMEM:LOG:INT'],
  TRIG: ['TRIG:PORT', 'TRIG:EDGE', 'TRIG:PULS'], TRIGIN: ['TRIG:ACT', 'TRIG:WHEN'], LOGIC: ['DIG:ENAB'],
};
const FIRST = ['VOLT', 'CURR:LIM'];
export const setQueries = (has: (g: string) => boolean) => [...FIRST, ...SET_BASE, ...Object.keys(SET_GROUPS).filter(has).flatMap(g => SET_GROUPS[g])];
/** In older files: the discharge relay as it stood (before 12-22), and the choice of auto-range by hardware (before 12-27).
 *  Read, never sent: the unit switches by software. */
const OLD = new Set(['OUTP:DISC', 'CURR:RANG:MODE']);
const KNOWN = new Set([...OLD, ...FIRST, ...SET_BASE, ...Object.values(SET_GROUPS).flat()]);
/** Answers and arguments are the same plain words and numbers. Anything else could carry a second command. */
const PLAIN = /^[-+\w.,]{1,64}$/;

export interface SettingsFile { app: 'PowerAnalyzer'; kind: 'settings'; format: 1; model: string; firmware: string; saved: string; settings: Record<string, string> }
export function parseSettings(text: string): SettingsFile {
  let f: SettingsFile;
  try { f = JSON.parse(text); } catch { throw new Error('Not a settings file.'); }
  if (f?.app !== 'PowerAnalyzer' || f.kind !== 'settings' || typeof f.settings !== 'object' || !f.settings) throw new Error('Not a settings file.');
  if (f.format !== 1) throw new Error('Newer settings file. Update the app.');
  for (const [k, v] of Object.entries(f.settings)) if (!KNOWN.has(k) || typeof v !== 'string' || !PLAIN.test(v)) throw new Error(`Setting not known: ${k.slice(0, 24)}.`);
  return f;
}

/** What cannot be set with the output off. */
export const importNote = (s: Record<string, string>) => (s['OUTP:REL'] === 'CLOS' ? 'Relay on Auto: Closed needs the output on.' : null);

/** The commands in order. `now`: the unit's own set point and range switch points. */
export function importPlan(s: Record<string, string>, now: Record<string, string>): string[] {
  const out = ['OUTP OFF'], left = new Map(Object.entries(s).filter(([k]) => !OLD.has(k)));
  // One command sets a fixed range, the other Auto. Files without the range keep the one of the moment.
  if (left.has('CURR:RANG')) left.delete(left.get('CURR:RANG:AUTO') === '0' ? 'CURR:RANG:AUTO' : 'CURR:RANG');
  if (left.get('OUTP:REL') === 'CLOS') left.set('OUTP:REL', 'AUTO'); // see importNote
  const put = (k: string) => { const v = left.get(k); if (v !== undefined) { out.push(`${k} ${v}`); left.delete(k); } };
  for (const k of FIRST) if (left.has(k) && Number(now[k]) > Number(left.get(k))) out.push(`${k} ${left.get(k)}`);
  for (const k of ['VOLT:PROT', 'VOLT:MAX', 'CURR:MAX', 'CURR:PROT', 'CURR:PROT:DEL']) put(k);
  // LOW stays under MID at every step.
  for (const k of Number(left.get('CURR:RANG:LOW')) >= Number(now['CURR:RANG:MID']) ? ['CURR:RANG:MID', 'CURR:RANG:LOW'] : ['CURR:RANG:LOW', 'CURR:RANG:MID']) put(k);
  for (const k of [...left.keys()]) if (!FIRST.includes(k)) put(k);
  FIRST.forEach(put);
  return out;
}
