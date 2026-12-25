// "Keep last 30 s": the raw samples still held, in a new tab. Used by the legend's button and by its command.
import { signal } from '@preact/signals';
import { nowS, RAW_KEEP } from '@/state/stream';
import { rawCapture } from '@/state/trigger';
import { showToast } from '@/state/ui';

export const keeping = signal(false);
export async function keepLast() {
  if (keeping.peek()) return;
  keeping.value = true;
  try { const now = nowS(), name = await rawCapture('kept', Math.max(0, now - RAW_KEEP), now); showToast(`Kept as ${name}.`, 2500, { kind: 'ok' }); }
  catch (e) { showToast(`Not kept: ${(e as Error).message}`, 6000, { kind: 'error' }); }
  finally { keeping.value = false; }
}
