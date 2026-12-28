// The battery types in use. In the app on the unit they are read from BATT.TXT on its card, the same file the unit's
// screen reads; the desktop app and the demo have their own copy (batttypes.ts).
import { signal } from '@preact/signals';
import type { BattType } from './battmath.ts';
import { TYPES } from './batttypes.ts';
import { BATT_FILE, parseBatts } from './battfile.ts';

const onCard = typeof __PA_DEVICE__ !== 'undefined' && __PA_DEVICE__;
export const types = signal<BattType[]>(onCard ? [] : TYPES);
/** Why there are none, in the unit's words. */
export const typesWhy = signal<string | null>(null);

export async function loadTypes() {
  try {
    const r = await fetch(BATT_FILE, { cache: 'no-store' });
    if (!r.ok) { typesWhy.value = r.status === 404 ? 'No batteries on the card' : 'SD card read failed'; return; }
    const t = parseBatts(await r.text());
    typesWhy.value = t ? null : 'Battery file is damaged';
    if (t) types.value = t;
  } catch { typesWhy.value = 'SD card read failed'; }
}
if (onCard) void loadTypes();
