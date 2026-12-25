// "Calibrate current": the prompt, the run and the result. Opened by its own button under Zero.
import { useEffect, useLayoutEffect, useState } from 'preact/hooks';
import { link } from '@/state/stream';
import { ask, noSet, send, unit } from '@/state/unit';
import { closeDialog } from '@/state/ui';
import { leftText, parseCurCal, spanText, WARM_S, type CurCal as Cal } from '@/state/curcal';
import { Dialog } from './Modal';
import { eng } from './format';

const PARTS = ['Relay open', 'Relay closed', 'Save'];

export function CurCalDialog() {
  const [c, setC] = useState<Cal | null>(null), [old, setOld] = useState(true);
  const no = noSet('CURCAL'), l = link.value;
  useEffect(() => {
    let on = true;
    const read = async () => { const v = parseCurCal(await ask('SENS:CURR:CAL:STAT?')); if (on && v) { setC(v); if (v.state === 'run') setOld(false); } };
    void read(); const t = setInterval(() => void read(), 500);
    return () => { on = false; clearInterval(t); };
  }, [l]);
  // A result from before this window was opened is not shown again.
  const state = !c || (old && c.state !== 'run') ? 'idle' : c.state;
  // Esc does not hide a run: the output is up to 15 V. Only Stop ends it.
  useLayoutEffect(() => {
    if (state !== 'run') return;
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); } };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, [state]);
  const start = async () => { if (await send('SENS:CURR:CAL')) setOld(false); };
  const stop = async () => { await send('SENS:CURR:CAL:ABOR'); };

  if (state === 'run' && c) {
    return (
      <Dialog title="Calibrate current" width={460} cls="files" busy foot={<><span class="fl">{leftText(c.left)}</span><button class="btn2" onClick={() => void stop()}>Stop</button></>}>
        <div class="dlg-b">
          <p class="say">Leave the output empty. It goes up to 15 V.</p>
          <div class="calbar" role="progressbar" aria-label="Calibration" aria-valuemin={0} aria-valuemax={100} aria-valuenow={Math.round(c.pct)}><i style={`width:${c.pct}%`}></i></div>
          <div class="steps">{PARTS.map((p, i) => (
            <div class={`step ${i < c.part ? 'done' : i === c.part ? 'cur' : ''}`} key={p}><span class="n">{i + 1}</span><span class="t">{p}</span>
              <span class={`st ${i < c.part ? 'ok' : 'mut'}`}>{i < c.part ? 'Done' : i === c.part ? 'Running' : 'To do'}</span></div>))}</div>
        </div>
      </Dialog>
    );
  }
  if (state === 'done' && c) {
    return (
      <Dialog title="Current calibrated" width={460} cls="files" foot={<><span class="fl">Saved in the unit. Output is off.</span><button class="btn2 pri" onClick={closeDialog}>Close</button></>}>
        <div class="dlg-b"><table class="meas"><tbody><tr><th>Range</th><th>Was off by, at most</th></tr>
          {['Low', 'Mid', 'High'].map((r, i) => <tr key={r}><td class="mut">{r}</td><td>{eng(Math.abs(c.off[i]), 'A', 3)}</td></tr>)}</tbody></table></div>
      </Dialog>
    );
  }
  if ((state === 'load' || state === 'stopped') && c) {
    return (
      <Dialog title={state === 'load' ? 'Output not empty' : 'Calibration stopped'} width={460} cls="files" foot={<><span class="fl">Nothing was changed. Output is off.</span>
        <button class="btn2" onClick={closeDialog}>Close</button><button class="btn2 pri" disabled={!!no} onClick={() => void start()}>Start again</button></>}>
        <div class="dlg-b"><p class="say">{state === 'load' ? `${eng(c.load, 'A', 3)} flows out of the unit. Disconnect everything.` : 'The old calibration stays.'}</p></div>
      </Dialog>
    );
  }
  const up = c?.up ?? NaN, warm = up >= WARM_S, on = unit.value.output === true;
  return (
    <Dialog title="Calibrate current" width={460} cls="files" foot={<><span class="fl">{no ?? (on ? 'Your output turns off.' : '')}</span>
      <button class="btn2" onClick={closeDialog}>Cancel</button><button class="btn2 pri" disabled={!!no || !c} title={no} onClick={() => void start()}>{c && !warm ? 'Start anyway' : 'Start'}</button></>}>
      <div class="dlg-b">
        <p class="say">Sets the zero of all three ranges. Takes about 4 minutes.</p>
        <div class="steps">
          <div class={`step ${warm ? 'done' : 'warn'}`}><span class="n">1</span><span><span class="t">Unit is warm</span><br /><span class="d">{warm || !c ? 'Let it run for 20 minutes first.' : `Best in ${spanText(WARM_S - up + 59)}.`}</span></span>
            <span class={`st ${warm ? 'ok' : 'warn'}`}>{c ? `On for ${spanText(up)}` : '-'}</span></div>
          <div class="step"><span class="n">2</span><span><span class="t">Nothing on the output</span><br /><span class="d">Disconnect everything. The output goes up to 15 V.</span></span></div>
        </div>
      </div>
    </Dialog>
  );
}
