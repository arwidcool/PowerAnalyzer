// Downsample (mockup screen 48): rate 100 k, 10 k, 1 k or 100, keeps mean, min and max per step, saves a new recording.
import { useState } from 'preact/hooks';
import { tabs } from '@/state/capture';
import { SPS } from '@/state/stream';
import { RATES, whyNotRate, newSize, downsampleTab } from '@/state/recedit';
import { downFor } from '@/state/arcui';
import { Pop, anchorOf } from './ArcPop';
import { rateText } from './RecInfo';

const mb = (b: number) => (b >= 1e9 ? `${(b / 1e9).toFixed(2)} GB` : `${(b / 1e6).toFixed(b < 1e7 ? 1 : 0)} MB`);

export function Downsample() {
  const id = downFor.value;
  const tab = id === null ? null : tabs.value.find(t => t.id === id);
  const [rate, setRate] = useState(10000);
  if (!tab) return null;
  const c = tab.cap, why = whyNotRate(c, rate);
  const n = Math.round(c.counters[7] / 2);
  const now = `${rateText(c.rate >= SPS ? SPS : c.rate)}, ${n >= 1e6 ? `${(n / 1e6).toFixed(1)} M` : n.toLocaleString('en')} samples, ${c.source ? mb(c.source.size) : mb(c.n * 82)}`;
  const close = () => (downFor.value = null);
  const go = () => { if (why) return; close(); void downsampleTab(tab.id, rate); };
  return (
    <Pop anchor={{ ...anchorOf(tab.id), x: anchorOf(tab.id).x + 320 }} w={420} onClose={close} label="Downsample">
      <div class="hd">Downsample {c.name}</div>
      <div class="arc-kv">
        <span>Now</span><b>{now}</b>
        <span>New rate</span>
        <b><div class="seg sm">{RATES.map(r => <button key={r.rate} class={rate === r.rate ? 'on' : ''} disabled={!!whyNotRate(c, r.rate)} title={whyNotRate(c, r.rate) ?? undefined} onClick={() => setRate(r.rate)}>{r.label}</button>)}</div></b>
        <span>Keeps</span><b>Mean, min and max per step</b>
        <span>New size</span><b>{why ? '-' : mb(newSize(c, rate))}</b>
      </div>
      <div class="dlg-f"><span class="fl">{why ?? 'Saves as a new recording.'}</span>
        <button class="btn2 sm" onClick={close}>Cancel</button>
        <button class="btn2 sm pri" data-primary disabled={!!why} onClick={go}>Downsample</button></div>
    </Pop>
  );
}
