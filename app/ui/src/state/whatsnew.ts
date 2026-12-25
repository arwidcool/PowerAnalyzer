// What's new per version (screen 79). Newest first. One entry per release: add it with the version's number.
import { newer } from '../update/state.ts';
export interface News { version: string; items: { title: string; line: string; desktop?: string }[] }
export const NEWS: News[] = [
  { version: '0.1.0', items: [
    { title: 'Record starts at once', line: 'Saved to Downloads when you stop.', desktop: 'Saved while it runs.' },
    { title: 'Keep last 30 s', line: 'Opens what you just saw in a tab.' },
    { title: 'Graph and controls in own windows', line: 'Press Detach.' },
    { title: 'Average under every figure', line: 'For the shown part.' },
    { title: 'Smoother live plot', line: 'The trace moves evenly.' },
  ] },
];
/** The entries this app has, never one of a later version. */
export const upTo = (app: string, news = NEWS) => news.filter(n => !newer(n.version, app));
/** What to show at the start. `seen`: the version that last ran here, null when none was noted. */
export function toShow(app: string, seen: string | null, first: boolean, news = NEWS): News[] {
  if (seen === null) return first ? [] : upTo(app, news).slice(0, 1);
  return newer(app, seen) ? upTo(app, news).filter(n => newer(n.version, seen)) : [];
}
export interface Mem { seen: string | null; show: boolean }
export function readMem(json: string | null): Mem {
  try { const v = JSON.parse(json || '{}'); return { seen: typeof v?.seen === 'string' ? v.seen : null, show: v?.show !== false }; } catch { return { seen: null, show: true }; }
}
