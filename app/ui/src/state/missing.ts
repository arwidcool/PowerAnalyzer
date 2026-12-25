// Samples without a value in a span, by kind. Only lost ones are a fault: red. Skipped ones are amber. What the unit did
// not measure (some hundred a second, a supply check or a range change) is in the tooltip and the Not measured column. Pure, tests/charge.test.mjs.
import { eng } from '../shell/format.ts';
import { KIND_WHY, LOST, NOT_MEASURED, SKIPPED } from './gapkind.ts';
import type { Missing } from './selmath.ts';

const SPS = 400_000;
export const spanOf = (points: number) => eng(points / SPS, 's', 3);
export interface Mark { cls: string; text: string; title: string }
export function lossMarks(s: Missing | null | undefined): Mark[] {
  if (!s) return [];
  const o: Mark[] = [];
  if (s.lost > 0) o.push({ cls: 'lostmk', text: `${spanOf(s.lost)} missing`, title: KIND_WHY[LOST] });
  if (s.skipped > 0) o.push({ cls: 'lostmk skip', text: `${spanOf(s.skipped)} skipped`, title: KIND_WHY[SKIPPED] });
  return o;
}
/** Tooltip of a span. Undefined with every sample measured. */
export const noneTip = (s: Missing | null | undefined) => (s && s.unmeasured > 0 ? `Not measured ${spanOf(s.unmeasured)}. ${KIND_WHY[NOT_MEASURED]}` : undefined);
