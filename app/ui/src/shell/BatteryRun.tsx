// The running battery in the Readings pane (mockup screen 66). Every figure comes from SOUR:BATT?.
import { useState } from 'preact/hooks';
import { battery, peakDrop, send, sendAll, locked } from '@/state/unit';
import { running, stopBattery, type BattCfg } from '@/state/volt';
import { runtimeH, packCurve, shortName } from '@/state/battmath';
import { socAtVolts } from '@/state/battend';
import { focusNow } from './focus';
import { BattChart } from './BattChart';

const hours = (h: number) => (h >= 100 ? `${Math.round(h)} h` : h >= 1 ? `${h.toFixed(1)} h` : h * 60 >= 1 ? `${(h * 60).toFixed(1)} min` : `${Math.round(h * 3600)} s`);

export function BatteryRun({ meanA }: { meanA: number }) {
  const b = battery.value, c: BattCfg | null = running.value;
  const [chg, setChg] = useState<string | null>(null);
  if (!b || !b.state || !c) return null;
  const no = locked.value;
  const pack = packCurve(c.curve, c.cells);
  const left = (b.soc / 100) * c.capAh * 1000;
  // The unit stops when the voltage at the mean current falls below the cut-off, before the charge is used up.
  const end = socAtVolts(c.curve, c.cut + (isFinite(meanA) ? Math.max(0, meanA) : 0) * c.res);
  const run = runtimeH(Math.max(0, b.soc - end), c.capAh, meanA, c.speed);
  const state = b.state === 2 ? 'Paused' : b.state === 3 ? 'Empty' : null;
  const kv = (k: string, v: string) => <div class="bkv"><span>{k}</span><b>{v}</b></div>;
  const n = chg === null ? NaN : Number(chg.replace(',', '.'));
  const setCharge = () => { if (chg !== null && chg.trim() !== '' && n >= 0 && n <= 100) { void send(`SOUR:BATT:SOC ${n}`); setChg(null); } };
  return (
    <div class="panel battrun"><h2>Battery{state && <span class="r">{state}</span>}</h2>
      <div class="bsub">{shortName(c.name)}, {c.cells} {c.cells === 1 ? 'cell' : 'cells'}, {+(c.capAh * 1000).toFixed(3)} mAh{c.speed > 1 ? `, ${c.speed}x` : ''}</div>
      <BattChart curve={pack} soc={b.soc} w={304} h={170} />
      <div class="bkvs">
        {kv('Charge left', `${left >= 100 ? Math.round(left) : left.toFixed(3)} mAh`)}
        {kv('No-load voltage', `${b.noLoad.toFixed(3)} V`)}
        {kv('Drop at peak', `${(peakDrop.value * 1000).toFixed(1)} mV`)}
        {kv(end > 0 ? 'Runs to cut-off' : 'Runs for', b.state === 3 || run === null || !isFinite(run) ? '-' : hours(run))}
      </div>
      <div class="bbtns">
        {b.state === 2 ? <button class="btn2" disabled={!!no} title={no} onClick={() => void sendAll(['SOUR:BATT:STAT ON'])}>Resume</button>
          : <button class="btn2" disabled={!!no || b.state === 3} title={no} onClick={() => void send('SOUR:BATT:STAT PAUS')}>Pause</button>}
        <button class="btn2" disabled={!!no} title={no} onClick={() => setChg(chg === null ? String(Math.round(b.soc)) : null)}>Set charge</button>
        <button class="btn2" disabled={!!no} title={no} onClick={() => void stopBattery()}>Stop</button>
      </div>
      {chg !== null && <div class="bbtns"><span class="fld"><input value={chg} ref={focusNow} aria-label="Charge" onInput={e => setChg((e.target as HTMLInputElement).value)}
        onKeyDown={e => { if (e.key === 'Enter') setCharge(); if (e.key === 'Escape') { e.stopPropagation(); setChg(null); } }} /><u>%</u></span>
        <button class="btn2 sm" disabled={!!no || !(n >= 0 && n <= 100)} onClick={setCharge}>Set</button></div>}
    </div>
  );
}
