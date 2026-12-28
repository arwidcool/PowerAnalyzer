// View state shared by the plot, the legend chips, the dock and the menus.
import { signal } from '@preact/signals';
import { WIN_MIN, WIN_MAX } from './stream';
import { layout, fly } from '@/shell/Dock';

export const WIN_KEY = 'pa.window';
export const clampWin = (s: number) => Math.min(WIN_MAX, Math.max(WIN_MIN, s));
export const WINDOWS: [string, number][] = [['200 ms', 0.2], ['2 s', 2], ['20 s', 20], ['10 min', 600]];
export const logI = signal(false), hold = signal(false);
/** Live plot cursors A and B, stream seconds; shown while cursor mode is on. */
export const liveCursors = signal<[number | null, number | null]>([null, null]);
export const cursorMode = signal(false);
export const win = signal(clampWin(parseFloat(localStorage.getItem(WIN_KEY) ?? '') || 2));
/** The marks of the internal capacitor are drawn (state/ownspan.ts). */
export const ownOn = signal(localStorage.getItem('pa.ownMarks') !== '0');
export function setOwn(on: boolean) { ownOn.value = on; try { localStorage.setItem('pa.ownMarks', on ? '1' : '0'); } catch { /* session only */ } }
/** The marks of the relays are drawn (state/relays.ts). */
export const relaysOn = signal(localStorage.getItem('pa.relayMarks') !== '0');
export function setRelays(on: boolean) { relaysOn.value = on; try { localStorage.setItem('pa.relayMarks', on ? '1' : '0'); } catch { /* session only */ } }
/** The marks where the unit measured something else are drawn. Off: the line goes on over them (owner 12-28). Lost and skipped always show. */
export const gapsOn = signal(localStorage.getItem('pa.gapMarks') === '1');
export function setGaps(on: boolean) { gapsOn.value = on; try { localStorage.setItem('pa.gapMarks', on ? '1' : '0'); } catch { /* session only */ } }
/** Bottom dock tab shown. */
export type DockTab = 'Pulses' | 'Marks' | 'Checks' | 'Logic' | 'Trigger' | 'Captures' | 'Histogram' | 'Math' | 'Measure' | 'Spectrum' | 'Hardware' | 'Log' | 'Console' | 'Faults' | 'Activity';
export const DOCK_TABS: DockTab[] = ['Pulses', 'Marks', 'Checks', 'Logic', 'Trigger', 'Captures', 'Histogram', 'Math', 'Measure', 'Spectrum', 'Hardware', 'Log', 'Console', 'Faults', 'Activity'];
export const dock = signal<DockTab>('Logic');
/** Settings dialog: the page shown, null when closed. */
export const settingsPage = signal<string | null>(null);

/** Show a dock tab, and bring the dock out if it sits on a rail. */
/** Told of every tab asked for, so the layout can bring it out (state/arrangeStore.ts). */
export const dockAsked: ((t: DockTab) => void)[] = [];
export function showDock(t: DockTab) { dock.value = t; dockAsked.forEach(f => f(t)); if (layout.value.dock.p === 'rail') fly.value = { k: 'dock', sec: t }; }
export const showTrigger = () => showDock('Trigger');

/** Move the live plot to end at `t1` and show `w` seconds, held. */
export const liveJump = signal<{ t1: number; w: number; /** The references stay on the data. */ pan?: boolean } | null>(null);

/** Plot tracks shown (screen 43): current, voltage, power. At least one stays on. */
export type TrackId = 'I' | 'V' | 'P';
const TKEY = 'pa.tracks';
function loadTracks(): Record<TrackId, boolean> {
  try { return { I: true, V: true, P: true, ...JSON.parse(localStorage.getItem(TKEY) || '{}') }; } catch { return { I: true, V: true, P: true }; }
}
export const tracks = signal<Record<TrackId, boolean>>(loadTracks());
export const tracksOn = () => (['I', 'V', 'P'] as TrackId[]).filter(k => tracks.value[k]).length;
export function setTrack(k: TrackId, on: boolean) {
  if (!on && tracksOn() <= 1 && tracks.value[k]) return;
  tracks.value = { ...tracks.value, [k]: on };
  try { localStorage.setItem(TKEY, JSON.stringify(tracks.value)); } catch { /* storage off */ }
}
