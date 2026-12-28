// The REC mark on the unit's display: only the app knows when it records. Sent when this app's recording starts or
// stops, never on connect alone: another app may be recording. Firmware without SYST:REC gets nothing.
import { computed, effect, untracked } from '@preact/signals';
import { rec } from './record';
import { caps, send } from './unit';

const on = computed(() => !!rec.value);
const known = computed(() => caps.value.has('REC'));
/** Kept over a reload: a recording that went with the page leaves the mark on the unit, and it is taken off at the next start. */
const KEY = 'pa.recTold', kept = () => { try { return sessionStorage.getItem(KEY) === '1'; } catch { return false; } };
let told = false, stale = kept();
effect(() => {
  if (!known.value) { told = false; return; }
  const now = on.value;
  if (now === told && !stale) return;
  told = now; stale = false;
  try { if (now) sessionStorage.setItem(KEY, '1'); else sessionStorage.removeItem(KEY); } catch { /* this page only */ }
  untracked(() => void send(`SYST:REC ${now ? 1 : 0}`));
});
