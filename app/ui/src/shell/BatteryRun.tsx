// The running battery in the Readings pane (mockup screen 66). Every figure comes from SOUR:BATT?.
import { useEffect, useState } from 'preact/hooks';
import { battery, peakDrop, send, sendAll, locked, unit } from '@/state/unit';
import { running, stopBattery, readBattery, type BattCfg } from '@/state/volt';
import { runtimeH, packCurve, shortName } from '@/state/battmath';
import { socAtVolts } from '@/state/battend';
import { focusNow } from './focus';
import { BattChart } from './BattChart';

const mah = (x: number) => `${x >= 100 ? Math.round(x) : x.toFixed(3)} mAh`;
const hours = (h: number) => (h >= 100 ? `${Math.round(h)} h` : h >= 1 ? `${h.toFixed(1)} h` : h * 60 >= 1 ? `${(h * 60).toFixed(1)} min` : `${Math.round(h * 3600)} s`);

/** `win`: in the voltage window, with the way to another battery. */
export function BatteryRun({ meanA, win }: { meanA: number; win?: { other: () => void; done: () => void } }) {
  const b = battery.value, c: BattCfg | null = running.value;
  const [chg, setChg] = useState<string | null>(null);
  const lost = !!b?.state && !c;
  useEffect(() => { if (lost) void readBattery(); }, [lost]);
  if (!b || !b.state) return null;
  const stop = <button class={`btn2 ${win ? 'pri' : ''}`} disabled={!!locked.value} title={locked.value} onClick={() => { void stopBattery(); win?.done(); }}>Stop battery</button>;
  if (!c) return <div class={win ? 'battrun' : 'panel battrun'}><h2>Battery<span class="r">{Math.round(b.soc)} %</span></h2><div class="bbtns">{stop}</div></div>;
  const no = locked.value;
  const pack = packCurve(c.curve, c.cells);
  const left = (b.soc / 100) * c.capAh * 1000;
  // The unit stops when the voltage at the mean current falls below the cut-off, before the charge is used up.
  const end = socAtVolts(c.curve, c.cut + (isFinite(meanA) ? Math.max(0, meanA) : 0) * c.res);
  const run = runtimeH(Math.max(0, b.soc - end), c.capAh, meanA, c.speed);
  const off = unit.value.output === false;
  const state = b.state === 3 ? 'Empty' : off ? 'Output off, waits' : b.state === 2 ? 'Paused' : null;
  const kv = (k: string, v: string) => <div class="bkv"><span>{k}</span><b>{v}</b></div>;
  const n = chg === null ? NaN : Number(chg.replace(',', '.'));
  const setCharge = () => { if (chg !== null && chg.trim() !== '' && n >= 0 && n <= 100) { void send(`SOUR:BATT:SOC ${n}`); setChg(null); } };
  return (
    <div class={win ? 'battrun' : 'panel battrun'}><h2>Battery{state && <span class="r">{state}</span>}</h2>
      <div class="bsub">{shortName(c.name)}, {c.cells} {c.cells === 1 ? 'cell' : 'cells'}, {+(c.capAh * 1000).toFixed(3)} mAh{c.speed > 1 ? `, ${c.speed}x` : ''}</div>
      <BattChart curve={pack} soc={b.soc} w={win ? 480 : 304} h={win ? 220 : 170} />
      <div class="bkvs">
        {kv('Charge left', `${mah(left)}, ${b.soc.toFixed(b.soc >= 99.95 || b.soc < 10 ? 2 : 1)} %`)}
        {kv('Charge used', mah(b.usedAh * 1000))}
        {kv('No-load voltage', `${b.noLoad.toFixed(3)} V`)}
        {kv('Drop at peak', `${(peakDrop.value * 1000).toFixed(1)} mV`)}
        {kv(end > 0 ? 'Runs to cut-off' : 'Runs for', b.state === 3 || off || run === null || !isFinite(run) ? '-' : run > 87_600 ? 'Over 10 years' : hours(run))}
      </div>
      <div class="bbtns">
        {b.state === 2 ? <button class="btn2" disabled={!!no} title={no} onClick={() => void sendAll(['SOUR:BATT:STAT ON'])}>Resume</button>
          : <button class="btn2" disabled={!!no || b.state === 3} title={no} onClick={() => void send('SOUR:BATT:STAT PAUS')}>Pause</button>}
        <button class="btn2" disabled={!!no} title={no} onClick={() => setChg(chg === null ? String(Math.round(b.soc)) : null)}>Set charge</button>
        {win && <button class="btn2" disabled={!!no} title={no} onClick={win.other}>Other battery</button>}
        {stop}
      </div>
      {chg !== null && <div class="bbtns"><span class="fld"><input value={chg} ref={focusNow} aria-label="Charge" onInput={e => setChg((e.target as HTMLInputElement).value)}
        onKeyDown={e => { if (e.key === 'Enter') setCharge(); if (e.key === 'Escape') { e.stopPropagation(); setChg(null); } }} /><u>%</u></span>
        <button class="btn2 sm" disabled={!!no || !(n >= 0 && n <= 100)} onClick={setCharge}>Set</button></div>}
    </div>
  );
}
