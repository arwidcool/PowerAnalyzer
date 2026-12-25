// Selections of recordings are kept between starts: stored by what made the recording (reckey.ts), times from its first
// row, and put back when it is opened again. A note comes back the same way. Live selections are not kept: live time
// starts again with the app.
import { effect } from '@preact/signals';
import { tabs } from './capture';
import { sels, addSel } from './sel';
import { recKey } from './reckey';
import { restoreNote } from './recedit';
import { quiet } from './history';

const KEY = 'pa.sels';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
type Kept = { name: string; color: string; a: number; b: number }[];
const read = (): Record<string, Kept> => { try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; } };

/** Tabs whose selections were stored this session: emptied means deleted by the user. */
const had = new Set<number>();
const seen = new Set<number>();

effect(() => {
  const all = sels.value;
  if (automated) return;
  const m = read();
  let dirty = false;
  for (const t of tabs.peek()) {
    const list = all.filter(s => s.tab === t.id), k = recKey(t.cap.header);
    if (list.length) { m[k] = list.map(s => ({ name: s.name, color: s.color, a: s.t0 - t.cap.t0, b: s.t1 - t.cap.t0 })); had.add(t.id); dirty = true; }
    else if (had.delete(t.id)) { delete m[k]; dirty = true; }
  }
  if (!dirty) return;
  const keys = Object.keys(m);
  for (const k of keys.slice(0, Math.max(0, keys.length - 100))) delete m[k];
  try { localStorage.setItem(KEY, JSON.stringify(m)); } catch { /* session only */ }
});

effect(() => {
  for (const t of tabs.value) {
    if (seen.has(t.id)) continue;
    seen.add(t.id);
    // after the change that opened it: a project puts its own selections in first
    queueMicrotask(() => {
      restoreNote(t.cap);
      if (automated || sels.peek().some(s => s.tab === t.id)) return;
      const kept = read()[recKey(t.cap.header)];
      if (kept?.length) quiet(() => kept.forEach(k => addSel(k.name, k.color, t.id, t.cap.t0 + k.a, t.cap.t0 + k.b, t.cap.t0)));
    });
  }
});
