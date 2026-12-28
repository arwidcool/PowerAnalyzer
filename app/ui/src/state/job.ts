// A long action on screen: what it does, how far it is, and Cancel. Pure, tests/job.test.mjs.
import { signal } from '@preact/signals';

export class Cancelled extends Error { constructor() { super('Cancelled.'); this.name = 'Cancelled'; } }
/** `share`: 0 to 1, null until the first report. */
export const job = signal<{ text: string; share: number | null; cancel: () => void; asked: boolean } | null>(null);

/** `at` reports the share done and throws Cancelled once Cancel is pressed, so the work stops at its next report. */
export function startJob(text: string): { at: (share: number) => void; end: () => void } {
  let stop = false, mine: typeof job.value = null;
  const show = (share: number | null) => { job.value = mine = { text, share, cancel, asked: stop }; };
  const cancel = () => { if (stop) return; stop = true; if (job.value === mine) show(mine!.share); };
  show(null);
  return {
    at(share) {
      if (stop) throw new Cancelled();
      const s = Math.min(1, Math.max(0, share)), was = mine!.share;
      if (job.value === mine && (was === null || s - was >= 0.01 || s === 1 && was < 1)) show(s);
    },
    end() { if (job.value === mine) job.value = null; },
  };
}
