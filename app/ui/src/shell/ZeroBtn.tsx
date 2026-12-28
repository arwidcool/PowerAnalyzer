// The Zero current button: big, on the toolbar and in the instrument bar. The switch under it says which zero a click
// makes. Held for 2 s it makes the full one, as the key on the unit does.
import { useRef, useState } from 'preact/hooks';
import { zeroBusy, canZero, twoZeros, fullWhy, fullNow, setZeroFull, zeroCurrent, zeroed } from '@/state/zero';
import { has } from '@/state/unit';
import { runCommand, titleOf } from './commands';
import { Ico } from './icons';

const HOLD_MS = 2000;

export function ZeroBtn() {
  const busy = zeroBusy.value, own = has('CURCAL'), two = twoZeros() && !own, no = two ? fullWhy() : '', full = fullNow(), ref = zeroed();
  const [held, setHeld] = useState(false), t = useRef(0 as unknown as ReturnType<typeof setTimeout>), done = useRef(false);
  const stop = () => { clearTimeout(t.current); setHeld(false); };
  const down = (e: PointerEvent) => {
    done.current = false;
    if (e.button || !two || fullWhy()) return;
    setHeld(true);
    // A page that stood still hears of the release late: let it come first, else a short click would count as held.
    t.current = setTimeout(() => { t.current = setTimeout(() => { done.current = true; setHeld(false); void zeroCurrent(true); }, 60); }, HOLD_MS);
  };
  const main = (
    <button class={`btn2 zero-big ${busy ? 'busy' : ''} ${held ? 'held' : ''} ${ref ? 'ref' : ''}`} aria-pressed={ref} disabled={!canZero()} title={ref ? 'Undo zero' : two && !no ? `${titleOf('unit.zero')}. Hold 2 s for full.` : titleOf('unit.zero')}
      onPointerDown={down} onPointerUp={stop} onPointerLeave={stop} onPointerCancel={stop} onClick={() => { if (done.current) { done.current = false; return; } runCommand('unit.zero'); }}>
      <Ico n="zero" />{busy ? 'Zeroing' : ref ? 'Zeroed' : <>Zero<span class="zl"> current</span></>}
    </button>
  );
  if (own) return <>{main}<button class="btn2 curcal" disabled={!canZero()} title={titleOf('unit.curcal')} onClick={() => runCommand('unit.curcal')}>Calibrate current</button></>;
  if (!two) return main;
  return (
    <>{main}
      <div class="zero-sw" role="group" aria-label="Zero">
        <span class="zlab">Zero</span>
        <button class={full ? '' : 'on'} aria-pressed={!full} title="Under 1 s" onClick={() => setZeroFull(false)}>Fast</button>
        <button class={full ? 'on' : ''} aria-pressed={full} disabled={!!no} title={no || '10 s or more, most exact'} onClick={() => setZeroFull(true)}>Full</button>
      </div>
    </>
  );
}
