// The lines of the Console tab: the user's own, the unit's answers, and what an agent asked for.
import { signal } from '@preact/signals';

/** `scpi`: a line the user sent as SCPI, as typed (state/pycopy.ts). */
export interface Line { k: 'q' | 'a' | 'e' | 'ai' | 'm'; s: string; scpi?: string }
const KEEP = 1000;
export const conLines = signal<Line[]>([]);
export const conAdd = (k: Line['k'], s: string, scpi?: string) => { conLines.value = [...conLines.peek().slice(1 - KEEP), scpi === undefined ? { k, s } : { k, s, scpi }]; };
