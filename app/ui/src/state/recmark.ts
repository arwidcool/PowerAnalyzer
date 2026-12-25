// The REC mark on the unit's display: only the app knows when it records. Sent when this app's recording starts or
// stops, never on connect alone: another app may be recording. Firmware without SYST:REC gets nothing.
import { computed, effect, untracked } from '@preact/signals';
import { rec } from './record';
import { caps, send } from './unit';

const on = computed(() => !!rec.value);
const known = computed(() => caps.value.has('REC'));
let told = false;
effect(() => {
  if (!known.value) { told = false; return; }
  const now = on.value;
  if (now === told) return;
  told = now;
  untracked(() => void send(`SYST:REC ${now ? 1 : 0}`));
});
