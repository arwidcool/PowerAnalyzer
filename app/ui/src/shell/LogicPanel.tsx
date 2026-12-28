// The Logic dock tab: the lines of the digital port (Lines), the decoder (Decode, mockup 80) and the terminal (Send).
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { effect } from '@preact/signals';
import type { Tab } from '@/state/capture';
import { setView } from '@/state/capture';
import { liveJump } from '@/state/view';
import { frameTick, link } from '@/state/stream';
import { themeId, showToast } from '@/state/ui';
import { pinNames, setPinName } from '@/state/pins';
import { busOn } from '@/state/trackh';
import { copyText } from '@/state/clip';
import { has } from '@/state/unit';
import { saveBytes } from '@/link/desktop';
import { VIEWS, view, dec, setDec, port, busy, whyPort, usePort, setPort, makeOutput, makeInput, drive, pulse, pulseUs, listenTo, SNAP_HZ, type Mode } from '@/state/logic';
import { useLogic, newest, shown, allItems, LIST_MAX } from '@/state/logicrun';
import { BUS_PINS, ERR_BITS, K, LOGIC_SPS, PROTO_MASK, PROTOS, charText, decFault, decMask, decRole, errText, hex2, itemText, itemsCsv, laneText, speedText, tooFast, type DecSet } from '@/state/logicmath';
import { drawLines, type Row } from './logicdraw';
import { fontTick, prep, useCanvasSize } from './plot';
import { inTurn } from '@/state/turns';
import { Ico } from './icons';
import { NumFld, Row2, Seg, Sel, VList, pinOpts } from './LogicParts';
import { LogicSend } from './LogicSend';
import { clockOn, liveClock, plotClock } from '@/state/clock';
import { clockText } from '@/state/clocktext';
import { logMark, mainSel } from '@/state/sel';
import { sampleOf } from '@/state/busmsg';
import { dropStretch, inStretch, selectStretch } from './stretch';

export const VCC = 'Connect 3.3 to 5.5 V to VCC_EXT.';
const BAUDS = [300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600];
export interface Where { span: () => [number, number] | null; tab: Tab | null; follow: boolean }

export const logicRight = () => <><button class={`dtool ${busOn.value ? 'on' : ''}`} aria-pressed={busOn.value} title={busOn.value ? 'Hide it in the plot' : 'Show it in the plot'} onClick={() => (busOn.value = !busOn.value)}>In plot</button><Seg v={view.value} label="View" opts={VIEWS.filter(v => v !== 'Send' || has('DIGBUS')).map(v => [v, v])} set={v => (view.value = v)} /></>;

export function LogicPanel(w: Where) {
  usePort();
  return view.value === 'Send' && has('DIGBUS') ? <LogicSend /> : view.value === 'Decode' ? <Decode {...w} /> : <Lines {...w} />;
}

/** The traces, on the time shown in the plot. */
function Traces({ w, rows, most, left, pick = null }: { w: Where; rows: Row[]; most: number; left: number; pick?: number | null }) {
  const cv = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv);
  useLogic(w.tab, w.span, w.follow, () => ((cv.current?.clientWidth || 600) - left - 14) * (size.k || 1));
  const now = useRef(() => {});
  now.current = () => {
    const v = w.span(), res = newest.res?.tab === (w.tab?.id ?? 0) ? newest.res.out : null; if (!cv.current || !v) return;
    const off = w.tab ? w.tab.mark ?? w.tab.cap.t0 : v[1];
    drawLines(cv.current, { rows, hex: dec.peek().show === 'hex', most, left, pick }, res, v[0], v[1], off, w.tab ? null : clockOn.value ? clockText(liveClock.at(v[1]), 2) : `${v[1].toFixed(2)} s`, !w.tab, `${themeId.peek()}${fontTick.peek()}`, plotClock(w.tab?.id ?? 0, v[0]));
  };
  const on = useRef<number | null>(null);
  useEffect(() => {
    const id = w.tab?.id ?? 0;
    if (on.current === id || !cv.current || !size.w) { now.current(); return; }
    // another recording: a task of its own, empty until then
    prep(cv.current)[0].clearRect(0, 0, size.w, size.h);
    return inTurn(() => { on.current = id; now.current(); });
  });
  useEffect(() => { if (!w.follow) return; return effect(() => { frameTick.value; now.current(); }); }, [w.follow]);
  void shown.value.res; void themeId.value; void fontTick.value; void port.value; void clockOn.value;
  return <div class="plot lgcv"><canvas ref={cv}></canvas></div>;
}

/** What is wrong or missing with what is shown, in one line. */
function Notes({ w }: { w: Where }) {
  const s = shown.value, o = s.res?.out, p = port.value, need = decMask(dec.value), lines = view.value !== 'Decode';
  const miss = o ? [...Array(8).keys()].filter(i => need >> i & 1 && !(o.mask >> i & 1)).map(i => `D${i}`) : [];
  const out: [string, string][] = [];
  if (s.part !== null) out.push(['m', `Reading ${Math.round(s.part * 100)} %`]);
  if (s.error && !(lines && !w.tab && link.value && s.error === 'No samples yet.')) out.push([w.tab || link.value ? 'warn' : 'm', s.error]);
  if (s.note) out.push(['warn', s.note]);
  if (w.tab && o && !o.mask) out.push(['warn', 'No logic samples in this recording.']);
  else if (!lines && o && miss.length && !s.error) {
    out.push(['warn', !w.tab && (!p || p.listen === 'OFF') ? `The lines are not sampled. ${whyPort('DIGLIST') ?? 'Turn on Listen.'}` : `${miss.join(' and ')} ${miss.length > 1 ? 'are' : 'is'} not sampled.`]);
  }
  if (o && o.holes > 0 && o.mask) out.push(['warn', `Samples lost: ${(o.holes / LOGIC_SPS * 1e3).toPrecision(2)} ms.`]);
  if (!lines) {
    const f = decFault(dec.value), d = dec.value, sp = d.proto === 'UART' ? d.uart.baud : d.proto === 'I2C' ? (o?.clock || d.i2c.hz) : (o?.clock || d.spi.hz);
    if (f) out.unshift(['warn', f]);
    const fast = tooFast(d.proto, sp); if (fast) out.push(['warn', fast]);
    if (o && o.glitches > 0) out.push(['m', `${o.glitches} glitches of one sample left out.`]);
  } else if (!w.tab && p?.on && p.listen === 'OFF') out.push(['m', `Read ${SNAP_HZ} times a second. Listen samples them.`]);
  return <div class="labnote lgnote">{out.map(([k, t]) => <span key={t} class={k === 'warn' ? 'warn' : ''}>{t}</span>)}</div>;
}

export function PortSwitch() {
  const p = port.value, no = whyPort('DIGIO'), un = !!link.value && !no && !p;
  return <><button class={`tog ${p?.on ? 'on' : ''}`} role="switch" aria-checked={!!p?.on} aria-label="Port" disabled={!!no || !p} title={no ?? (un ? 'Not read.' : undefined)} onClick={() => void setPort(!p?.on)}></button></>;
}
/** Listening: the unit samples the lines of one bus into the stream. */
function Listen({ m }: { m: Mode | null }) {
  const no = whyPort('DIGLIST'), p = port.value, off = p && !p.on ? 'The port is off.' : undefined;
  if (m) return <><span class="lgl">Listen</span><button class={`tog ${p?.listen === m ? 'on' : ''}`} role="switch" aria-checked={p?.listen === m} aria-label="Listen" disabled={!!(no ?? off) || !p} title={no ?? off ?? 'Samples these lines.'} onClick={() => void listenTo(p?.listen === m ? 'OFF' : m)}></button></>;
  return <><span class="lgl">Listen</span><Sel v={p?.listen ?? 'OFF'} label="Listen" dis={no ?? off ?? (p ? undefined : 'Not read.')} opts={[['OFF', 'Off'], ...PROTOS.map(x => [x, x] as [Mode, string])]} set={x => void listenTo(x)} /></>;
}

/* ---------- Lines ---------- */
const lineRows: Row[] = Array.from({ length: 8 }, (_, i) => ({ label: `D${i}`, pin: i }));
function Lines(w: Where) {
  const p = port.value, no = whyPort('DIGIO'), names = pinNames.value, live = !w.tab, dis = no ?? (!p ? 'Not read.' : !p.on ? 'The port is off.' : undefined);
  return (
    <div class="lgwrap row lines">
      <div class="lgbar">
        <div><span class="lgl">Port</span><PortSwitch /></div>
        {no && link.value ? <span class="warn">{no}</span> : <span class="lgvcc">{VCC}</span>}
        <div><Listen m={null} /></div>
        {has('DIGOUT') && <div><span class="lgl">Pulse</span><NumFld value={pulseUs.value} unit="µs" lo={1} hi={1e6} label="Pulse length" onSet={v => (pulseUs.value = v)} dis={no} /></div>}
        {live || shown.value.res || shown.value.error ? <Notes w={w} /> : null}
      </div>
      <div class="lgscroll"><div class="lglines">
        <div class="lgpins">{names.map((n, i) => {
          const bit = 1 << i, out = !!p && !!(p.dir & bit), hi = p?.on ? !!(p.level & bit) : null, used = !!(busy.value & bit);
          const lock = used ? `${p!.mode !== 'OFF' && PROTO_MASK[p!.mode] & bit ? p!.mode : `Listen ${p!.listen}`} uses it.` : undefined;
          return (
            <div class={`lgpin ${out ? 'out' : ''}`} key={i}>
              <b>D{i}</b>
              <span class="fld"><input value={n} placeholder="Name" maxLength={24} aria-label={`D${i} name`} onInput={e => setPinName(i, e.currentTarget.value)} /></span>
              <span class="mut">{BUS_PINS[i]}</span>
              <span class="lglv"><i class={`pd ${hi ? 'hi' : ''}`}></i>{hi === null ? '-' : hi ? 'High' : 'Low'}</span>
              {out ? <>
                <Seg v={p!.out & bit ? 1 : 0} label={`D${i} level`} dis={dis ?? lock} opts={[[1, 'High'], [0, 'Low']]} set={v => void drive(i, !!v)} />
                <button class="mini-btn" disabled={!!(dis ?? lock)} title={dis ?? lock} onClick={() => void pulse(i)}>Pulse</button>
                <button class="mini-btn" disabled={!!no} title={no} aria-label={`D${i} to input`} onClick={() => void makeInput(i)}>To input</button>
              </> : lock ? <span class="lglock">{lock}</span>
                : <><span class="mut">Input</span>{has('DIGOUT') && <button class="mini-btn lgto" disabled={!!dis} title={dis ?? 'The unit drives this line.'} aria-label={`D${i} to output`} onClick={() => void makeOutput(i)}>To output</button>}</>}
            </div>
          );
        })}<div class="lgpad"></div></div>
        <Traces w={w} rows={lineRows} most={60} left={44} />
      </div></div>
    </div>
  );
}

/* ---------- Decode ---------- */
function rowsOf(d: DecSet): Row[] {
  const r: Row[] = [], line = (p: number) => { if (p >= 0) r.push({ label: `D${p}`, sub: pinNames.value[p]?.trim() || decRole(d, p), pin: p }); };
  if (d.proto === 'UART') { if (d.uart.tx >= 0) { line(d.uart.tx); r.push({ label: 'UART', sub: 'TX', pin: -1, lane: 0 }); } if (d.uart.rx >= 0) { line(d.uart.rx); r.push({ label: 'UART', sub: 'RX', pin: -1, lane: 1 }); } }
  else if (d.proto === 'I2C') { line(d.i2c.sda); line(d.i2c.scl); r.push({ label: 'I2C', pin: -1 }); }
  else { line(d.spi.cs); line(d.spi.sck); if (d.spi.mosi >= 0) { line(d.spi.mosi); r.push({ label: 'SPI', sub: 'MOSI', pin: -1, lane: 0 }); } if (d.spi.miso >= 0) { line(d.spi.miso); r.push({ label: 'SPI', sub: 'MISO', pin: -1, lane: 1 }); } }
  return r;
}
function Setup({ w }: { w: Where }) {
  const d = dec.value, u = d.uart, i = d.i2c, s = d.spi, o = shown.value.res?.out, p = port.value;
  const U = (x: Partial<DecSet['uart']>) => setDec({ uart: { ...u, ...x } }), I = (x: Partial<DecSet['i2c']>) => setDec({ i2c: { ...i, ...x } }), S = (x: Partial<DecSet['spi']>) => setDec({ spi: { ...s, ...x } });
  const pin = (n: string, v: number, set: (v: number) => void, none = false) => <label class="lgp">{n}<Sel v={v} label={`${n} pin`} opts={pinOpts(none)} set={set} /></label>;
  return (
    <div class="lgset">
      <Row2 n="Protocol"><Seg v={d.proto} label="Protocol" opts={PROTOS.map(x => [x, x])} set={v => { const on = p && p.listen !== 'OFF' && p.listen !== v; setDec({ proto: v }); if (on && !w.tab && !whyPort('DIGLIST')) void listenTo(v); }} />{!w.tab && <Listen m={d.proto} />}</Row2>
      {d.proto === 'UART' && <>
        <Row2 n="Pins">{pin('TX', u.tx, v => U({ tx: v }), true)}{pin('RX', u.rx, v => U({ rx: v }), true)}</Row2>
        <Row2 n="Speed"><NumFld value={u.baud} zero="Auto" unit="baud" lo={50} hi={1e6} list={BAUDS} label="Baud" onSet={v => U({ baud: v })} />{!u.baud && <span class="mut">{o?.baud ? speedText('UART', o.baud) : 'Not found yet.'}</span>}</Row2>
        <Row2 n="Frame"><Seg v={u.bits} label="Bits" opts={[[7, '7'], [8, '8']]} set={v => U({ bits: v as 7 | 8 })} /><Sel v={u.parity} label="Parity" opts={[['N', 'No parity'], ['E', 'Even'], ['O', 'Odd']]} set={v => U({ parity: v as 'N' })} /><Sel v={u.stop} label="Stop bits" opts={[[1, '1 stop'], [2, '2 stop']]} set={v => U({ stop: v as 1 | 2 })} /></Row2>
        <Row2 n="Idle level"><Seg v={u.inv ? 'L' : 'H'} label="Idle level" opts={[['H', 'High'], ['L', 'Low']]} set={v => U({ inv: v === 'L' })} /></Row2>
      </>}
      {d.proto === 'I2C' && <>
        <Row2 n="Pins">{pin('SDA', i.sda, v => I({ sda: v }))}{pin('SCL', i.scl, v => I({ scl: v }))}</Row2>
        <Row2 n="Speed"><NumFld value={i.hz} unit="Hz" lo={1} hi={1e7} list={[10_000, 50_000, 100_000, 400_000]} label="I2C clock" onSet={v => I({ hz: v })} />{!!o?.clock && <span class="mut">{speedText('I2C', o.clock)} seen</span>}</Row2>
      </>}
      {d.proto === 'SPI' && <>
        <Row2 n="Pins">{pin('CS', s.cs, v => S({ cs: v }), true)}{pin('SCK', s.sck, v => S({ sck: v }))}</Row2>
        <Row2 n="">{pin('MOSI', s.mosi, v => S({ mosi: v }), true)}{pin('MISO', s.miso, v => S({ miso: v }), true)}</Row2>
        <Row2 n="Speed"><NumFld value={s.hz} unit="Hz" lo={1} hi={1e8} list={[10_000, 50_000, 100_000, 1_000_000]} label="SPI clock" onSet={v => S({ hz: v })} />{!!o?.clock && <span class="mut">{speedText('SPI', o.clock)} seen</span>}</Row2>
        <Row2 n="Mode"><Seg v={s.mode} label="SPI mode" opts={[[0, '0'], [1, '1'], [2, '2'], [3, '3']]} set={v => S({ mode: v as 0 })} /><Seg v={s.order} label="Bit order" opts={[['MSB', 'MSB'], ['LSB', 'LSB']]} set={v => S({ order: v as 'MSB' })} /></Row2>
        <Row2 n="CS active"><Seg v={s.act} label="CS active" dis={s.cs < 0 ? 'No CS pin.' : undefined} opts={[['LOW', 'Low'], ['HIGH', 'High']]} set={v => S({ act: v as 'LOW' })} /></Row2>
      </>}
      <Row2 n="Show as"><Seg v={d.show} label="Show as" opts={[['text', 'Text'], ['hex', 'Hex']]} set={v => setDec({ show: v })} /></Row2>
    </div>
  );
}
function Decode(w: Where) {
  const d = dec.value, [pick, setPick] = useState<number | null>(null), [bad, setBad] = useState(false), [work, setWork] = useState(false);
  const list = shown.value.list, all = list?.items, fault = decFault(d);
  const rows = useMemo(() => rowsOf(d), [d, pinNames.value]);
  // Only the errors: their places in the list.
  const at = useMemo(() => { if (!bad || !all) return null; const o: number[] = []; for (let i = 0; i < all.length; i += 6) if (all[i + 5] & ERR_BITS) o.push(i); return o; }, [all, bad]);
  const n = at ? at.length : (all?.length ?? 0) / 6, t00 = w.tab ? w.tab.mark ?? w.tab.cap.t0 : 0;
  useEffect(() => setPick(null), [d, w.tab?.id]);
  const tab = w.tab?.id ?? 0, own = useRef<unknown>(null);
  /** A click marks the item on the plot, a Shift-click on another selects the time between the two: as in the Log tab. */
  const mark = (s: number, text: string, more: boolean) => {
    const t = sampleOf(s) / LOGIC_SPS;
    if (more && pick !== null && pick !== s) { selectStretch(tab, sampleOf(pick) / LOGIC_SPS, t); own.current = mainSel.peek(); return; }
    if (mainSel.peek() && mainSel.peek() === own.current) dropStretch(tab);
    logMark.value = { tab, t, text }; go(s);
  };
  /** Puts the item in the middle of the plot. `near`: with some 14 items in view. */
  const go = (s: number, near = 0) => {
    setPick(s);
    const v = w.span(); if (!v) return;
    const t = s / LOGIC_SPS, len = near ? Math.max(near / LOGIC_SPS * 14, 1e-4) : v[1] - v[0];
    if (!w.tab) { liveJump.value = { t1: t + len / 2, w: len }; return; }
    const c = w.tab.cap, a = Math.max(c.t0, Math.min(t - len / 2, c.t1 - len)); setView(w.tab.id, [a, a + len]);
  };
  const csv = async (save: boolean) => {
    setWork(true);
    try {
      const it = await allItems(w.tab), base = t00 * LOGIC_SPS;
      if (base) for (let i = 0; i < it.length; i += 6) { it[i] -= base; it[i + 1] -= base; }
      const text = itemsCsv(d.proto, it);
      if (!save) { if (await copyText(text)) showToast(`Copied ${it.length / 6} rows.`, 2500, { kind: 'ok' }); return; }
      const f = await saveBytes(new TextEncoder().encode(text), `${w.tab?.cap.name ?? 'live'}-${d.proto.toLowerCase()}.csv`, { name: 'CSV', ext: 'csv' });
      if (f) showToast(`Saved ${f.split(/[\\/]/).pop()}.`, 3000, { kind: 'ok' });
    } catch (e) { showToast(`Not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); } finally { setWork(false); }
  };
  const row = (r: number) => {
    const i = at ? at[r] : r * 6, a = all!, kind = a[i + 2], val = a[i + 4], e = errText(kind, a[i + 5] & ERR_BITS), byte = kind === K.Data;
    return (
      <div key={r} class={`lgit ${pick === a[i] || inStretch(tab, sampleOf(a[i]) / LOGIC_SPS) ? 'on' : ''}`} role="button" title={e || 'Double-click: zoom in.'} onClick={e => mark(a[i], `${(sampleOf(a[i]) / LOGIC_SPS - t00).toFixed(6)} s ${byte && d.show !== 'hex' ? charText(val) : itemText(kind, val, 'hex')}`, e.shiftKey)} onDblClick={() => go(a[i], a[i + 1] - a[i])}>
        <span>{(a[i] / LOGIC_SPS - t00).toFixed(6)}</span><span class="mut">{laneText(d.proto, a[i + 3])}</span>
        <b>{byte ? (d.show === 'hex' ? hex2(val) : charText(val)) : itemText(kind, val, 'hex')}</b><span class="mut">{byte ? (d.show === 'hex' ? charText(val) : hex2(val)) : ''}</span><span class="bad">{e}</span></div>
    );
  };
  return (
    <div class="lgwrap row">
      <Setup w={w} />
      <div class="lgmid"><Traces w={w} rows={fault ? [] : rows} most={54} left={58} pick={pick} /><Notes w={w} /></div>
      <div class="lglist">
        <div class="lglh"><span>{list && list.total > LIST_MAX ? `Newest ${LIST_MAX.toLocaleString('en')} of ${list.total.toLocaleString('en')}` : `${(list?.total ?? 0).toLocaleString('en')} decoded`}</span>
          <button class={`chip ${bad ? 'on' : ''}`} aria-pressed={bad} onClick={() => setBad(!bad)}>Errors</button>
          <button class="dtool" disabled={!n || work} title={n ? undefined : 'Nothing decoded yet.'} onClick={() => void csv(false)}>Copy</button><button class="dtool" disabled={!n || work} title={n ? 'Save as CSV' : 'Nothing decoded yet.'} aria-label="Save as CSV" onClick={() => void csv(true)}><Ico n="download" /></button></div>
        {n ? <VList n={n} h={22} row={row} stick={w.follow} /> : <div class="logempty">{at && all?.length ? 'No errors.' : 'Nothing decoded yet.'}</div>}
      </div>
    </div>
  );
}
