// What identifies a recording after a rename or a new start: when it started, on which unit, and how it was made
// (a crop or a downsample). Never its name.
import type { CapHeader } from './capture';

export const recKey = (h: CapHeader | null) => `${h?.started ?? ''}|${h?.unit ?? ''}|${h?.from ? `${h.from.t0}|${h.from.t1}|${h.from.rate ?? ''}` : ''}${h?.made ? `|${h.made}` : ''}`;
