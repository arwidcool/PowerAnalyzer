// The side panes as tabs (owner 12-27, mockup 10): two sets in each pane, one above the other. The sections and their order
// come from the layout (arrange.ts), so what is moved, hidden or put by in a named layout shows here too.
// No signals and no page here (tests/sidetabs.test.mjs).
import type { SecId } from './arrange.ts';

export const SIDE_TABS = ['Output', 'Ranges', 'Limits', 'Unit', 'Statistics', 'Trigger', 'Port', 'Events', 'Pins', 'Record', 'Pulses', 'Battery', 'Active/Sleep', 'Totals', 'Readings', 'Selections', 'Recordings'] as const;
export type SideTab = typeof SIDE_TABS[number];
const OF: Record<SecId, SideTab[]> = {
  relays: ['Output'], range: ['Ranges'], prot: ['Limits'], instrument: ['Unit'], device: ['Unit'], stats: ['Statistics', 'Trigger', 'Port', 'Events'], port: ['Pins'],
  pulses: ['Pulses'], battlife: ['Battery', 'Active/Sleep'], totals: ['Totals'], readings: ['Readings'], selections: ['Selections', 'Recordings'],
};
/** The lower set of a pane. */
const LOW: SecId[] = ['stats', 'port', 'selections'];
export const secTabs = (id: SecId) => OF[id];
export const tabSec = (t: SideTab): SecId | null => (Object.keys(OF) as SecId[]).find(k => OF[k].includes(t)) ?? null;

/** The tabs of a pane, upper and lower set, each once. `rec`: a recording is in front: its figures come first in the right
 *  pane, and what only counts live stays out. One set alone has the whole pane. */
export function sideSets(ids: readonly SecId[], rec: boolean, right: boolean): SideTab[][] {
  const pick = (low: boolean) => [...new Set(ids.filter(id => LOW.includes(id) === low && !(rec && (id === 'totals' || id === 'readings'))).flatMap(id => OF[id]))];
  const up: SideTab[] = [...(rec && right ? ['Record' as const] : []), ...pick(false)], low = pick(true);
  return [up, low].filter(s => s.length);
}
/** The tab a set shows: the wanted one when it is there, else the first. */
export const shownIn = (set: readonly SideTab[], want: string | undefined): SideTab => set.find(t => t === want) ?? set[0];
/** Where the picked tab of a set is kept: a recording has its own. */
export const slotOf = (right: boolean, low: boolean, rec: boolean) => `${right ? 'r' : 'l'}${low ? 2 : 1}${rec && right && !low ? 'c' : ''}`;
export const isLow = (set: readonly SideTab[]) => { const s = tabSec(set[0]); return !!s && LOW.includes(s); };

/** The kept choice, broken or not. */
export interface SideKept { act: Record<string, string>; share: { l: number; r: number } }
export const SHARE = { l: 0.46, r: 0.7 };
export function readSide(text: string | null | undefined): SideKept {
  const out: SideKept = { act: {}, share: { ...SHARE } };
  try {
    const r = JSON.parse(text ?? '') as { act?: Record<string, unknown>; share?: Record<string, unknown> };
    for (const [k, v] of Object.entries(r.act ?? {})) if (/^[lr][12]c?$/.test(k) && (SIDE_TABS as readonly unknown[]).includes(v)) out.act[k] = v as string;
    for (const k of ['l', 'r'] as const) { const v = r.share?.[k]; if (typeof v === 'number' && v >= 0.15 && v <= 0.85) out.share[k] = v; }
  } catch { /* the start values */ }
  return out;
}
