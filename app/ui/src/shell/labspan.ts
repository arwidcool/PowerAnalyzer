// Which part the Math, Measure and Spectrum tabs work on.
import { mainSel, sels, toolSel } from '@/state/sel';
import type { Span } from '@/state/lab';

/** `ab`: between the cursors, else the selection drawn or picked on this tab, else null. `auto`: that, else what is shown. */
export function labSpan(of: 'shown' | 'ab' | 'auto', c: [number | null, number | null], tab: number, view: [number, number] | null): Span | null {
  if (of !== 'shown') {
    if (c[0] !== null && c[1] !== null && c[0] !== c[1]) return { t0: Math.min(c[0], c[1]), t1: Math.max(c[0], c[1]), how: 'ab' };
    const m = mainSel.value, s = m?.tab === tab ? m : sels.value.find(x => x.id === toolSel.value && x.tab === tab);
    if (s && s.t1 > s.t0) return { t0: s.t0, t1: s.t1, how: 'sel' };
    if (of === 'ab') return null;
  }
  return view ? { t0: view[0], t1: view[1], how: 'shown' } : null;
}
