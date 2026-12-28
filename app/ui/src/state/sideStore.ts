// Which tab each set of the side panes shows and how high the sets are: kept in localStorage, and in a project file.
import { effect, signal } from '@preact/signals';
import { readSide, type SideKept } from './sidetabs';

const KEY = 'pa.sidetabs', automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
export const side = signal<SideKept>(readSide(automated ? null : globalThis.localStorage?.getItem(KEY)));
let first = side.peek();
effect(() => { const v = side.value; if (v !== first && !automated) try { localStorage.setItem(KEY, JSON.stringify(v)); } catch { /* session only */ } });
/** The settings of a project that was opened. */
export const applySide = (text: string) => { side.value = readSide(text); };
