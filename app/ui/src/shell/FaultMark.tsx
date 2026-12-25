// The fault on the live plot (mockup 06): a line where the output was cut, and the over-voltage trip level.
import { signal } from '@preact/signals';
import { link } from '@/state/stream';
import { unit, faultLog, type FaultSeen } from '@/state/unit';
import { liveJump } from '@/state/view';
import { activeTab } from '@/state/capture';
import { paneGeo, L as PL, R as PR } from './plot';

/** The newest fault of the link in use that still is there, or was shown. */
const shown = signal<number | null>(null);
export const canShow = (f: FaultSeen | undefined) => !!f && f.cut !== null && f.link === link.value;
/** Move the live plot to the fault and hold it there. */
export function showMoment(f: FaultSeen) {
  if (!canShow(f)) return;
  shown.value = f.at; activeTab.value = 0;
  liveJump.value = { t1: f.cut!.t + 0.6, w: 2 };
}

export function FaultMark({ cv, t0, t1 }: { cv: HTMLCanvasElement | null; t0: number; t1: number }) {
  const list = faultLog.value.filter(f => canShow(f) && (f.cleared === null || f.at === shown.value) && f.cut!.t >= t0 && f.cut!.t <= t1);
  if (!cv || !list.length) return null;
  const geo = paneGeo(cv), pw = cv.clientWidth - PL - PR; if (!geo.length || !(pw > 10)) return null;
  const top = geo[0].top, end = geo[geo.length - 1], volts = geo.find(g => g.label === 'VOLTAGE'), trip = unit.value.ovp;
  const y = volts && trip !== null && list.some(f => /over-voltage/i.test(f.name)) ? volts.yv(trip) : NaN;
  return (
    <div class="plotmarks">
      {list.map(f => <div key={f.at} class="fmark" style={`left:${PL + (f.cut!.t - t0) / (t1 - t0) * pw}px;top:${top}px;height:${end.top + end.ph - top}px`}><span>{f.name}, {f.code}</span></div>)}
      {volts && y >= volts.top && y <= volts.top + volts.ph && <div class="ftrip" style={`left:${PL}px;width:${pw}px;top:${y}px`}><span>{+trip!.toFixed(3)} V trip</span></div>}
    </div>
  );
}
