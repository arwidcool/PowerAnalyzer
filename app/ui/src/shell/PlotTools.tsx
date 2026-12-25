// Buttons of the plot's tool row for the time axis.
import { clockOn, clockWhy, setClock } from '@/state/clock';
import { setSnap, snapOn, snapStep } from '@/state/snap';
import { hotkeyParen } from './commands';
import { span } from './format';

export function SnapBtn({ tab }: { tab: number }) {
  const on = snapOn.value, st = on ? snapStep(tab) : 0;
  return <>{st > 0 && <span class="lg mut">{span(st)} steps</span>}
    <button class={`dtool ${on ? 'on' : ''}`} aria-pressed={on} title={on ? 'Snap off' : `Snap cursors and edges to current steps${hotkeyParen('plot.snap')}`} onClick={() => setSnap(!on)}>Snap</button></>;
}

export function ClockBtn({ tab }: { tab: number }) {
  const no = clockWhy(tab), on = clockOn.value;
  return <button class={`dtool ${on && !no ? 'on' : ''}`} aria-pressed={on} disabled={!!no} title={no ?? (on ? 'Show seconds' : `Show time of day${hotkeyParen('plot.clock')}`)} onClick={() => setClock(!on)}>Clock</button>;
}
