// Left pane sections fold to one line with a live summary (screen 56). The state is kept. A section the user never
// folded or opened takes its default.
import { signal } from '@preact/signals';
import type { ComponentChildren } from 'preact';

const KEY = 'pa.fold';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function load(): Record<string, boolean> {
  if (automated) return {};
  try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; }
}
/** True: open. */
export const folds = signal<Record<string, boolean>>(load());
export function setFold(id: string, open: boolean) {
  folds.value = { ...folds.value, [id]: open };
  if (!automated) try { localStorage.setItem(KEY, JSON.stringify(folds.value)); } catch { /* session only */ }
}

export function Fold({ id, name, sum, open = true, children }: { id: string; name: string; sum: string; open?: boolean; children: ComponentChildren }) {
  const on = folds.value[id] ?? open;
  return (
    <div class={`fold ${on ? 'open' : ''}`} data-fold={id}>
      <button class="foldh" aria-expanded={on} onClick={() => setFold(id, !on)}><i>{on ? '▾' : '▸'}</i><b>{name}</b><span>{sum}</span></button>
      {on && children}
    </div>
  );
}
