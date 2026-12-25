// Digital port D0 to D7 (mockup screen 46): the names the user gives the lines. Names show on the Logic tracks and are
// exported for the Log tab (`pinLabel`). Saved in localStorage "pa.pins". `pinLevels` follows the
// port while something shows it (state/logic.ts).
import { signal, effect } from '@preact/signals';

export const PIN_COUNT = 8;
const KEY = 'pa.pins';
const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
function load(): string[] {
  if (automated || typeof localStorage === 'undefined') return [];
  try { const a = JSON.parse(localStorage.getItem(KEY) || '[]'); return Array.isArray(a) ? a.map(x => (typeof x === 'string' ? x : '')) : []; } catch { return []; }
}
const s0 = load();
/** One name per line, '' for none. */
export const pinNames = signal<string[]>(Array.from({ length: PIN_COUNT }, (_, i) => s0[i] ?? ''));
/** Live level of each line, or null while the unit sends none. */
export const pinLevels = signal<boolean[] | null>(null);

export const setPinName = (i: number, name: string) => { pinNames.value = pinNames.peek().map((n, k) => (k === i ? name.slice(0, 24) : n)); };
/** "D0" or "D0 nRF RESET". */
export const pinLabel = (i: number, names = pinNames.value) => (names[i]?.trim() ? `D${i} ${names[i].trim()}` : `D${i}`);
/** The tag of a line on its own: "D0". */
export const pinTag = (i: number) => `D${i}`;

effect(() => {
  if (automated) return;
  try { localStorage.setItem(KEY, JSON.stringify(pinNames.value)); } catch { /* session only */ }
});
