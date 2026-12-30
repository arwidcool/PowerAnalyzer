// Digital port (mockup screen 46): the Instrument pane section with the port switch and the eight lines D0 to D7, each
// with a name the user types and the live High or Low. Direction, levels and buses are in the Logic tab.
import { useEffect } from 'preact/hooks';
import { link } from '@/state/stream';
import { ext, has, readOne, why } from '@/state/unit';
import { pinNames, setPinName } from '@/state/pins';
import { port, usePort } from '@/state/logic';
import { BUS_PINS } from '@/state/logicmath';
import { showDock } from '@/state/view';
import { PortSwitch, VCC } from './LogicPanel';

export function PortSection() {
  const names = pinNames.value, p = port.value, old = !!link.value && has('LOGIC') && !has('DIGIO');
  usePort();
  // Firmware without DIGIO: only the levels, read one by one.
  useEffect(() => { if (!old) return; const t = setInterval(() => void readOne('DIG:STAT'), 500); return () => clearInterval(t); }, [old]);
  const bits = !link.value ? NaN : p ? (p.on ? p.level : NaN) : old && ext.value['DIG:ENAB'] === '1' ? Number(ext.value['DIG:STAT']) : NaN;
  return (
    <div class="sec" data-sec="port"><h3>Digital port<span class="r">{p ? <span class="pill sm"><i class={p.on ? '' : 'off'}></i>{p.on ? 'On' : 'Off'}</span> : null}</span></h3>
      <div class="frow" title={why('DIGIO')}><span>Logic port</span><PortSwitch /></div>
      <div class="note">{VCC}</div>
      <div style="margin-top:8px">{names.map((n, i) => {
        const hi = isFinite(bits) ? !!(bits & (1 << i)) : null;
        return (
          <div class="pinrow" key={i}><span>D{i}</span>
            <span class="fld"><input value={n} placeholder={BUS_PINS[i]} maxLength={24} aria-label={`D${i} name`} onInput={e => setPinName(i, (e.target as HTMLInputElement).value)} /></span>
            <span class={`pd ${hi ? 'hi' : ''}`}></span><span class="lv">{hi === null ? '-' : hi ? 'High' : 'Low'}</span></div>
        );
      })}</div>
      <div class="frow"><span></span><button class="mini-btn" onClick={() => showDock('Logic')}>Open Logic</button></div>
    </div>
  );
}
