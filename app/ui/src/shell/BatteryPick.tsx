// Battery emulation setup (mockup screen 65): the type, its curve, the cell count and the pack's figures.
import { useEffect, useState } from 'preact/hooks';
import { unit, noSet, NEED_FW } from '@/state/unit';
import { battCfg, myBatteries, startBattery, cfgOf, closeSet, readBattery, type BattCfg } from '@/state/volt';
import { types, typesWhy } from '@/state/batts';
import { shortName, rangeText, packCurve, packTooHigh, ocvAt, parseCurveCsv } from '@/state/battmath';
import { showToast } from '@/state/ui';
import { focusNow } from './focus';
import { BattChart, MiniCurve } from './BattChart';

function Fld({ n, v, u, scale = 1, lo, hi, int, dp, onSet }: { dp?: number; n: string; v: number; u: string; scale?: number; lo: number; hi: number; int?: boolean; onSet: (v: number) => void }) {
  const plain = String(+(v * scale).toFixed(4));
  const shown = dp && !plain.includes('.') ? (v * scale).toFixed(dp) : plain;
  const [txt, setTxt] = useState<string | null>(null);
  const x = Number((txt ?? shown).replace(',', '.'));
  const bad = txt !== null && !(txt.trim() !== '' && isFinite(x) && x >= lo && x <= hi && (!int || Number.isInteger(x)));
  return (
    <label class="frow"><span>{n}</span><span class={`fld ${bad ? 'bad' : ''}`}><input value={txt ?? shown} aria-label={n} aria-invalid={bad}
      onInput={e => {
        const t = (e.target as HTMLInputElement).value; setTxt(t);
        const y = Number(t.replace(',', '.'));
        if (t.trim() !== '' && isFinite(y) && y >= lo && y <= hi && (!int || Number.isInteger(y))) onSet(y / scale);
      }}
      onBlur={() => setTxt(null)} /><u>{u}</u></span></label>
  );
}

export function BatteryPick({ onCancel }: { onCancel: () => void }) {
  const [c, setC] = useState<BattCfg>(battCfg.peek());
  const [naming, setNaming] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const set = (p: Partial<BattCfg>) => setC(o => ({ ...o, ...p }));
  // What the unit's own screen chose shows here too.
  useEffect(() => { void readBattery(); return battCfg.subscribe(v => setC(v)); }, []);
  const none = !(c.curve[20] > 0);
  const pack = packCurve(c.curve, c.cells), tooHigh = packTooHigh(c.curve, c.cells);
  const no = noSet('BATT'), lim = unit.value.limitA ?? 0;
  const ocv = ocvAt(pack, c.soc);

  const imp = (el: HTMLInputElement) => {
    const f = el.files?.[0]; el.value = '';
    if (!f) return;
    void f.text().then(t => {
      const r = parseCurveCsv(t);
      if ('error' in r) { showToast(`Import failed: ${r.error}`, 5000, { kind: 'error' }); return; }
      set({ name: f.name.replace(/\.csv$/i, '').slice(0, 32), type: 'custom', curve: r.curve, cells: 1, cut: r.curve[0] });
      showToast('Curve read.', 2000, { kind: 'ok' });
    });
  };
  const save = () => {
    const name = (naming ?? '').trim().slice(0, 32);
    if (!name) return;
    const b = { ...c, name };
    myBatteries.value = [...myBatteries.peek().filter(x => x.name !== name), b];
    setC(b); setNaming(null); showToast(`Saved ${name}.`, 2000, { kind: 'ok' });
  };
  const start = async () => {
    battCfg.value = c;
    setBusy(true);
    const ok = await startBattery(c);
    setBusy(false);
    if (ok) closeSet();
  };
  const item = (b: BattCfg, sub: string, on: boolean, pick: () => void, del?: () => void) => (
    <div class={`btype ${on ? 'on' : ''}`} role="option" aria-selected={on} tabIndex={0} key={b.name} onClick={pick}
      onKeyDown={e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); e.stopPropagation(); pick(); } }}>
      <MiniCurve curve={b.curve} /><span><b>{b.name}</b><br /><small>{sub}</small></span>
      {del && <button class="x" title="Remove" aria-label={`Remove ${b.name}`} onClick={e => { e.stopPropagation(); del(); }}>×</button>}
    </div>
  );
  const stat = (k: string, v: string) => <div><div class="k">{k}</div><b>{v}</b></div>;

  return (
    <>
      <div class="bgrid">
        <div class="blist" role="listbox" aria-label="Battery type">
          {typesWhy.value && <div class="berr">{typesWhy.value}</div>}
          {types.value.map(t => item(cfgOf(t), rangeText(t.curve), c.type === t.id && !myBatteries.value.some(m => m.name === c.name),
            () => set({ ...cfgOf(t), soc: c.soc, speed: c.speed, empty: c.empty })))}
          {myBatteries.value.map(m => item(m, `${m.cells} ${m.cells === 1 ? 'cell' : 'cells'}, ${+(m.capAh * 1000).toFixed(3)} mAh`, c.name === m.name,
            () => setC(m), () => (myBatteries.value = myBatteries.peek().filter(x => x.name !== m.name))))}
          <div class="imp"><label class="btn2 sm">Import curve<input type="file" accept=".csv" style="display:none" onChange={e => imp(e.target as HTMLInputElement)} /></label></div>
        </div>
        <div class="bmid">
          <b class="bt">{shortName(c.name)}, {c.cells} {c.cells === 1 ? 'cell' : 'cells'}</b>
          <div class="bsub">{c.type === 'custom' ? 'Imported curve' : 'Typical curve'}. Voltage against charge left</div>
          <BattChart curve={pack} soc={c.soc} w={480} h={300} />
          <div class="bstats">
            {stat('Starts at', `${ocv.toFixed(3)} V`)}
            {stat(`At ${+(lim * 1000).toFixed(1)} mA`, `${Math.max(0, ocv - lim * c.res * c.cells).toFixed(3)} V`)}
            {stat('Empty at', `${(c.cut * c.cells).toFixed(3)} V`)}
          </div>
          {tooHigh && <div class="berr">Pack is over 15 V.</div>}
        </div>
        <div class="bright">
          <Fld key={`n${c.name}`} n="Cells in series" v={c.cells} u="" lo={1} hi={16} int onSet={v => set({ cells: v })} />
          <Fld key={`c${c.name}`} n="Capacity" v={c.capAh} u="mAh" scale={1000} lo={0.001} hi={1000000} onSet={v => set({ capAh: v })} />
          <Fld n="Start charge" v={c.soc} u="%" lo={0} hi={100} onSet={v => set({ soc: v })} />
          <Fld key={`r${c.name}`} n="Resistance" v={c.res} u="mΩ" scale={1000} lo={0} hi={200000 / c.cells} onSet={v => set({ res: v })} />
          <Fld key={`k${c.name}`} n="Cut-off" dp={1} v={c.cut} u="V" lo={0} hi={15} onSet={v => set({ cut: v })} />
          <div class="blab">Drain speed</div>
          <div class="seg sm">{([1, 10, 100] as const).map(s => <button key={s} class={c.speed === s ? 'on' : ''} onClick={() => set({ speed: s })}>{s === 1 ? 'Real' : `${s}x`}</button>)}</div>
          <div class="blab">When empty</div>
          <div class="seg sm">{(['OFF', 'HOLD'] as const).map(e => <button key={e} class={c.empty === e ? 'on' : ''} onClick={() => set({ empty: e })}>{e === 'OFF' ? 'Output off' : 'Hold'}</button>)}</div>
        </div>
      </div>
      <div class="bfoot">
        {naming === null ? <button class="btn2" onClick={() => setNaming(c.type === 'custom' ? c.name : `${c.name} pack`)}>Save battery</button>
          : <><span class="fld"><input class="bname" value={naming} ref={focusNow} aria-label="Battery name" maxLength={32} onInput={e => setNaming((e.target as HTMLInputElement).value)}
            onKeyDown={e => { if (e.key === 'Enter') { e.stopPropagation(); save(); } if (e.key === 'Escape') { e.stopPropagation(); setNaming(null); } }} /></span>
            <button class="btn2" onClick={save}>Save</button></>}
        <span class="sp"></span>
        {no === NEED_FW && <span class="mut">{NEED_FW}</span>}
        <button class="btn2" onClick={onCancel}>Cancel</button>
        <button class="btn2 pri" data-primary disabled={!!no || tooHigh || busy || none || c.soc <= 0} title={no ?? (tooHigh ? 'Pack is over 15 V.' : c.soc <= 0 ? 'Charge is 0 %.' : undefined)}
          onClick={() => void start()}>Start battery</button>
      </div>
    </>
  );
}
