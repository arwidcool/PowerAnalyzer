// Settings > System > Settings file (mockup 20): Export reads every setting from the unit, Import turns the output off,
// sends them and reads the unit back. state/settingsfile.ts holds the rules.
import { link } from '@/state/stream';
import { has, refresh, unit } from '@/state/unit';
import { showToast } from '@/state/ui';
import { saveBytes } from '@/link/desktop';
import { setQueries, parseSettings, importPlan, importNote, type SettingsFile } from '@/state/settingsfile';

export async function exportSettings() {
  const l = link.peek(), u = unit.peek(); if (!l) return;
  try {
    const settings: Record<string, string> = {};
    for (const q of setQueries(has)) settings[q] = (await l.scpi(`${q}?`)).trim().replace(/"/g, '');
    const f: SettingsFile = { app: 'PowerAnalyzer', kind: 'settings', format: 1, model: u.model, firmware: u.firmware, saved: new Date().toISOString(), settings };
    parseSettings(JSON.stringify(f)); // an answer the import would refuse is an error now, not later
    const n = await saveBytes(new TextEncoder().encode(JSON.stringify(f, null, 2)), 'poweranalyzer-settings.json', { name: 'Settings', ext: 'json' });
    if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' });
  } catch (e) { showToast(`Not exported: ${(e as Error).message}`, 6000, { kind: 'error' }); }
}

export async function importSettings(file: File) {
  const l = link.peek(); if (!l) return;
  let done = 0, n = 0, at = '';
  try {
    const f = parseSettings(await file.text()), now: Record<string, string> = {};
    const missing = Object.keys(f.settings).find(k => !setQueries(has).includes(k));
    if (missing) throw new Error(`The unit has no ${missing}.`);
    for (const q of ['VOLT', 'CURR:LIM', ...(has('ARANGE') ? ['CURR:RANG:MID'] : [])]) now[q] = await l.scpi(`${q}?`);
    const plan = importPlan(f.settings, now); n = plan.length;
    for (at of plan) { await l.scpi(at); done++; }
    const note = importNote(f.settings);
    showToast(`Settings imported. Output is off.${note ? ` ${note}` : ''}`, note ? 6000 : 3000, { kind: 'ok' });
  } catch (e) { showToast(n ? `Stopped at ${at}, ${done} of ${n} done: ${(e as Error).message}` : `Not imported: ${(e as Error).message}`, 8000, { kind: 'error' }); }
  if (n) await refresh();
}
