// The span "Crop to selection" takes on a tab: its selection, else cursors A and B.
import { activeSpan } from './sel';
import { reviewCursors } from '@/shell/Review';

export function reviewSpan(tab: number): [number, number] | null {
  const s = activeSpan(tab);
  if (s && s.id !== 'view' && s.tab === tab && s.t1 > s.t0) return [s.t0, s.t1];
  const c = reviewCursors.value;
  if (c.id === tab && c.c[0] !== null && c.c[1] !== null && c.c[0] !== c.c[1]) return [Math.min(c.c[0], c.c[1]), Math.max(c.c[0], c.c[1])];
  return null;
}
