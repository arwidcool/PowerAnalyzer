// The Peaks choice of current and power, kept per user in this browser.
import { signal } from '@preact/signals';
import { PEAK_MODES, type PeakMode } from './peakmath';

// a new name with 0.1.34: everything on screen is in the scale unless the user picks another way again
const KEY = 'pa.peaks2';
const read = (): PeakMode => { try { const v = globalThis.localStorage?.getItem(KEY); return PEAK_MODES.find(m => m[0] === v)?.[0] ?? 'scale'; } catch { return 'scale'; } };
export const peakMode = signal<PeakMode>(read());
export function setPeakMode(m: PeakMode) { peakMode.value = m; try { globalThis.localStorage?.setItem(KEY, m); } catch { /* session only */ } }
