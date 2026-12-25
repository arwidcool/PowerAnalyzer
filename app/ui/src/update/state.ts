// Update panel state. `updateOpen` is set by Help > Check for updates.
import { signal } from '@preact/signals';

export const updateOpen = signal(false);

/** 0.2.10 > 0.2.9; a -rc tail sorts below the release. Same order as pa-update `version.rs`. */
export function newer(a: string, b: string): boolean {
  const key = (v: string) => {
    const [core, pre] = v.trim().replace(/^v/i, '').split('+')[0].split('-', 2) as [string, string | undefined];
    const n = core.split('.').map(x => parseInt(x, 10) || 0);
    while (n.length < 4) n.push(0);
    return { n, pre };
  };
  const x = key(a), y = key(b);
  for (let i = 0; i < Math.max(x.n.length, y.n.length); i++) {
    const d = (x.n[i] ?? 0) - (y.n[i] ?? 0);
    if (d) return d > 0;
  }
  if (x.pre === y.pre) return false;
  if (!x.pre) return true;
  if (!y.pre) return false;
  return x.pre.localeCompare(y.pre, undefined, { numeric: true }) > 0;
}
