// The Instrument pane folded to a 52 px rail (mockup screen 43): output button, mode, set voltage and limit written
// upright, the I V P D track switches, and the counts of recordings and selections.
import { link } from '@/state/stream';
import { unit, trips, outLock } from '@/state/unit';
import { libMini } from '@/state/ui';
import { tracks } from '@/state/view';
import { tabs } from '@/state/capture';
import { sels, mainSel, selMode } from '@/state/sel';
import { layout, place } from './Dock';
import { runCommand, titleOf, hotkeyParen } from './commands';
import { Mode } from './Readouts';
import { dock } from '@/state/view';

export function MiniRail() {
  const u = unit.value, nd = !link.value, out = u.output === true, lock = outLock(), fault = trips.value.length > 0 && !out, blocked = nd || fault || !!lock;
  const tr = tracks.value, dockOn = layout.value.dock.p !== 'rail' && dock.value === 'Logic';
  const side = (m: 'sel' | 'rec') => { selMode.value = m; if (layout.value.side.p === 'rail') place('side', 'dock'); };
  const trk = (k: 'I' | 'V' | 'P', c: string) => (
    <button class={`rb ${tr[k] ? 'on' : ''}`} style={tr[k] ? `color:${c};border-color:${c}` : ''} aria-pressed={tr[k]} title={`${titleOf(`view.track.${k}`)}`} onClick={() => runCommand(`view.track.${k}`)}>{k}</button>);
  return (
    <div class="minirail">
      <button class="rb" title="Open the Instrument pane" onClick={() => (libMini.value = false)}>»</button>
      <div class="sep"></div>
      <button class={`rb out ${out ? '' : 'off'} ${blocked ? 'blocked' : ''}`} disabled={blocked} aria-pressed={out}
        title={nd ? 'No instrument. Connect first.' : lock ?? (fault ? 'Clear the fault first.' : out ? `Output off${hotkeyParen('unit.output')}` : 'Output on')}
        onClick={() => runCommand(out ? 'unit.output' : 'unit.outputOn')}>{out ? 'ON' : 'OFF'}</button>
      <Mode />
      <div class="vt" title="Set voltage" style="color:var(--text)">{u.setV === null || nd ? '-' : `${u.setV.toFixed(4)} V`}</div>
      <div class="vt" title="Current limit" style="color:var(--muted)">{u.limitA === null || nd ? '-' : `${Math.round(u.limitA * 1000)} mA`}</div>
      <div class="sep"></div>
      {trk('I', 'var(--tr2)')}{trk('V', 'var(--tr1)')}{trk('P', 'var(--tr3)')}
      <button class={`rb ${dockOn ? 'on' : ''}`} aria-pressed={dockOn} title={titleOf('view.track.D')} onClick={() => runCommand('view.track.D')}>D</button>
      <div class="sep"></div>
      <button class="rb" title="Recordings" onClick={() => side('rec')}>R<small>{tabs.value.length + 1}</small></button>
      <button class="rb" title="Selections" onClick={() => side('sel')}>S<small>{sels.value.length + (mainSel.value ? 1 : 0)}</small></button>
    </div>
  );
}
