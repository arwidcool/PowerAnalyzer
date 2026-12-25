// Accent colour and trace colours (mockup screen 52, Settings > Display). Only CSS variables change (styles/arc-disp.css,
// keyed on data-accent and data-traces on <html>), so the base theme stays as it is. Saved in localStorage "pa.look".
import { signal, effect } from '@preact/signals';
import { fontTick } from '@/shell/plot';

export type AccentId = 'orange' | 'blue' | 'green' | 'yellow';
export const ACCENTS: { id: AccentId; label: string; hex: string }[] = [
  { id: 'orange', label: 'Orange', hex: '#FF6B00' }, { id: 'blue', label: 'Blue', hex: '#4FA3FF' },
  { id: 'green', label: 'Green', hex: '#3DDC97' }, { id: 'yellow', label: 'Yellow', hex: '#F5C400' },
];
export type TraceSet = 'standard' | 'safe';
/** Trace colours (voltage, current, power) per set, as the CSS gives them on a dark ground. */
export const TRACE_SWATCH: Record<TraceSet, [string, string, string]> = { standard: ['#FFE14D', '#22C55E', '#FF6B00'], safe: ['#E69F00', '#56B4E9', '#CC79A7'] };

const KEY = 'pa.look';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function load(): Record<string, unknown> {
  if (automated || typeof localStorage === 'undefined') return {};
  try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; }
}
const s0 = load();
export const accent = signal<AccentId>(ACCENTS.some(a => a.id === s0.accent) ? s0.accent as AccentId : 'orange');
export const traceSet = signal<TraceSet>(s0.traces === 'safe' ? 'safe' : 'standard');
export const resetLook = () => { accent.value = 'orange'; traceSet.value = 'standard'; };

effect(() => {
  const h = document.documentElement;
  h.setAttribute('data-accent', accent.value);
  h.setAttribute('data-traces', traceSet.value);
  // the plot reads the colours when it draws: ask for a new draw once the attributes are set
  fontTick.value = fontTick.peek() + 1;
  if (automated) return;
  try { localStorage.setItem(KEY, JSON.stringify({ accent: accent.value, traces: traceSet.value })); } catch { /* session only */ }
});
