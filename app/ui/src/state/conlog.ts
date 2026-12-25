// The lines of the Console tab: the user's own, the unit's answers, and what an agent asked for.
import { signal } from '@preact/signals';

export interface Line { k: 'q' | 'a' | 'e' | 'ai' | 'm'; s: string }
const KEEP = 1000;
export const conLines = signal<Line[]>([]);
export const conAdd = (k: Line['k'], s: string) => { conLines.value = [...conLines.peek().slice(1 - KEEP), { k, s }]; };
