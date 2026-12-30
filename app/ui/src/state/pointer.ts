// Where the pointer is on a plot: its tab and the share of the width. The main plot and the logic lines both set it, so each
// draws the time pointed at on the other.
import { signal } from '@preact/signals';

export interface At { tab: number; f: number; /** Set by the logic lines, not by the plot. */ lines?: boolean }
export const pointerAt = signal<At | null>(null);
