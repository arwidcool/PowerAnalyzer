// The Logic dock tab: the lines of the digital port (Lines), the decoder (Decode) and the terminal (Send).
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { setView } from '@/state/capture';
import { hold, liveJump, win } from '@/state/view';
import { link } from '@/state/stream';
import { showToast } from '@/state/ui';
import { pinNames, setPinName } from '@/state/pins';
import { busOn } from '@/state/trackh';
import { copyText } from '@/state/clip';
import { has } from '@/state/unit';
import { saveBytes } from '@/link/desktop';
import { VIEWS, view, dec, setDec, setBus, port, busy, whyPort, usePort, setPort, makeOutput, makeInput, drive, pulse, pulseUs, reading, startRead, stopRead, SNAP_HZ } from '@/state/logic';
import { shown, allItems, LIST_MAX } from '@/state/logicrun';
import { BUS_PINS, ERR_BITS, K, LOGIC_SPS, PROTO_MASK, PROTOS, charText, decFault, decMask, decRole, errText, hex2, itemText, itemsCsv, laneText, speedText, tooFast, type DecSet } from '@/state/logicmath';
import { CLOCK_MAX, SOCKET, errCount, gapText, groupFor, msgRows, shortSet, still, wires } from '@/state/logicview';
import type { Row } from './logicdraw';
import { Traces, type Where } from './LogicTraces';
import { Ico } from './icons';
import { NumFld, Row2, Seg, Sel, VList, pinOpts } from './LogicParts';
import { LogicSend } from './LogicSend';
import { timeText, zeroOf } from '@/state/clock';
import { logMark, mainSel } from '@/state/sel';
import { messages, sampleOf } from '@/state/busmsg';
import { dropStretch, inStretch, selectStretch } from './stretch';

export const VCC = 'Connect 3.3 to 5.5 V to VCC_EXT.';
const BAUDS = [300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600];

export const logicRight = () => <><button class={`dtool ${busOn.value ? 'on' : ''}`} aria-pressed={busOn.value} title={busOn.value ? 'Hide it in the plot' : 'Show it in the plot'} onClick={() => (busOn.value = !busOn.value)}>In plot</button><Seg v={view.value} label="View" opts={VIEWS.filter(v => v !== 'Send' || has('DIGBUS')).map(v => [v, v])} set={v => (view.value = v)} /></>;

export function LogicPanel(w: Where) {
  usePort();
  return view.value === 'Send' && has('DIGBUS') ? <LogicSend /> : view.value === 'Decode' ? <Decode {...w} /> : <Lines {...w} />;
}

const names = (mask: number) => [...Array(8).keys()].filter(i => mask >> i & 1).map(i => `D${i}`).join(', ');
/** What is wrong or missing with what is shown, one line each. */
function Notes({ w }: { w: Where }) {
  const s = shown.value, o = s.res?.out, p = port.value, d = dec.value, need = decMask(d), lines = view.value !== 'Decode', read = reading.value;
  const out: [string, string][] = [];
  if (s.part !== null) out.push(['m', `Reading ${Math.round(s.part * 100)} %`]);
  if (s.error && !(!w.tab && link.value && s.error === 'No samples yet.')) out.push([w.tab || link.value ? 'warn' : 'm', s.error]);
  if (s.note) out.push(['warn', s.note]);
  if (w.tab && o && !o.mask) out.push(['warn', 'No logic samples in this recording.']);
  else if (!lines && o?.mask && need & ~o.mask && !s.error) out.push(['warn', `${names(need & ~o.mask)} not sampled.`]);
  if (o && o.holes > 0 && o.mask) out.push(['warn', `Samples lost: ${gapText(o.holes / LOGIC_SPS)}.`]);
  if (!lines) {
    const f = decFault(d), fast = tooFast(d.proto, d.proto === 'UART' ? d.uart.baud : o?.clock ?? 0);
    if (f) out.unshift(['warn', f]); else if (!groupFor(d)) out.unshift(['warn', 'These pins are not sampled together.']);
    if (fast) out.push(['warn', fast]);
    if (o && o.glitches > 0) out.push(['m', `${o.glitches} glitches of one sample left out.`]);
  }
  if (!w.tab && w.follow && read && o?.view && o.view.per * o.view.high.length > LOGIC_SPS && still(o.view, PROTO_MASK[p!.listen as 'UART'])) out.push(['warn', `Nothing changes on ${names(PROTO_MASK[p!.listen as 'UART'])}. Check VCC_EXT, GND and the wires.`]);
  if (lines && !w.tab && p?.on) out.push(['m', read ? 'The others are read 2 times a second.' : `Now ${SNAP_HZ} levels a second. Read ${d.proto} shows every edge.`]);
  return <div class="labnote lgnote" role="status">{out.map(([k, t]) => <span key={t} class={k === 'warn' ? 'warn' : ''}>{t}</span>)}</div>;
}

export function PortSwitch() {
  const p = port.value, no = whyPort('DIGIO'), un = !!link.value && !no && !p;
  return <><button class={`tog ${p?.on ? 'on' : ''}`} role="switch" aria-checked={!!p?.on} aria-label="Port" disabled={!!no || !p} title={no ?? (un ? 'Not read.' : undefined)} onClick={() => void setPort(!p?.on)}></button></>;
}
/** Speed of the bus as read, 0 when nothing was. */
const speedNow = (d: DecSet, o?: { mask: number; baud: number; clock: number }) => (o?.mask ? (d.proto === 'UART' ? d.uart.baud || o.baud : o.clock) : 0) || 0;
/** Which bus, and the button that starts and stops reading it. A recording has only the bus. */
function BusRead({ w, speed }: { w: Where; speed?: boolean }) {
  const d = dec.value, no = whyPort('DIGLIST') ?? (port.value ? undefined : 'Not read.'), read = reading.value, o = shown.value.res?.out;
  // A plot that stands still is older than what is read from now on.
  const live = () => { if (w.tab || !hold.peek()) return; hold.value = false; if (win.peek() < 0.2) win.value = 2; };
  const sp = speedNow(d, o), other = port.value?.on && port.value.mode !== 'OFF' ? port.value.mode : null;
  return <>
    <Seg v={d.proto} label="Bus" opts={PROTOS.map(x => [x, x])} set={v => { if (read) live(); void setBus({ proto: v }); }} />
    {!w.tab && <button class={`mini-btn lgread ${read ? 'lgon' : 'pri'}`} disabled={!!no} title={no} onClick={() => { if (read) void stopRead(); else { live(); void startRead(); } }}>{read ? `Stop reading ${read}` : `Read ${d.proto}`}</button>}
    {speed && <div class="lgsp">{sp ? <b>{speedText(d.proto, sp)}</b> : read ? 'No bytes yet.' : other && !w.tab ? `Send uses ${other}.` : ''}</div>}
  </>;
}
/** The socket with the wires of the bus, and the button that starts. */
function Connect({ w }: { w: Where }) {
  const d = dec.value, no = whyPort('DIGLIST'), use = wires(d);
  if (w.tab || !link.value) return null;
  return (
    <div class="lgconn"><div>
      <div class="lgsock" aria-label="Logic port, pin 1 to 10">{SOCKET.map((s, i) => <span key={i} class={typeof s === 'string' || use.some(x => x.pin === s) ? 'on' : ''}><i>{i + 1}</i>{typeof s === 'string' ? s : `D${s}`}</span>)}</div>
      <div class="lgw">{use.map(x => <span key={x.pin}><b>D{x.pin}</b> to {x.to} of your device</span>)}<span><b>GND</b> to GND</span><span><b>VCC_EXT</b> to its supply, 3.3 to 5.5 V</span></div>
      <span class="mut">{no ?? `Then press Read ${d.proto}.`}</span>
    </div></div>
  );
}

/* ---------- Lines ---------- */
const lineRows: Row[] = Array.from({ length: 8 }, (_, i) => ({ label: `D${i}`, pin: i }));
function PinRow({ i, w }: { i: number; w: Where }) {
  const p = port.value, no = whyPort('DIGIO'), dis = no ?? (!p ? 'Not read.' : !p.on ? 'The port is off.' : undefined);
  const bit = 1 << i, out = !!p && !!(p.dir & bit), hi = p?.on && !w.tab ? !!(p.level & bit) : null;
  const by = !p || !(busy.value & bit) ? null : p.mode !== 'OFF' && PROTO_MASK[p.mode] & bit ? 'Used by Send' : 'Being read';
  return (
    <div class={`lgpin ${out ? 'out' : ''}`}>
      <b>{!w.tab && <i class={`pd ${hi ? 'hi' : ''}`}></i>}D{i}</b>
      <span class="fld"><input value={pinNames.value[i]} placeholder={BUS_PINS[i]} title={BUS_PINS[i]} maxLength={24} aria-label={`D${i} name`} onInput={e => setPinName(i, e.currentTarget.value)} /></span>
      {w.tab ? null : out ? <>
        <Seg v={p!.out & bit ? 1 : 0} label={`D${i} level`} dis={dis} opts={[[1, 'High'], [0, 'Low']]} set={v => void drive(i, !!v)} />
        <button class="mini-btn" disabled={!!dis} title={dis ?? `${p!.out & bit ? 'Low' : 'High'} for ${gapText(pulseUs.value / 1e6)}`} aria-label={`Pulse on D${i}`} onClick={() => void pulse(i)}>Pulse</button>
        <button class="mini-btn" disabled={!!no} title={no ?? 'Make it an input'} aria-label={`D${i} to input`} onClick={() => void makeInput(i)}>Input</button>
      </> : <><span class={`lglv ${hi ? 'hi' : ''}`}>{hi === null ? '-' : hi ? 'High' : 'Low'}</span>
        {by ? <span class="mut">{by}</span> : has('DIGOUT') && <button class="mini-btn lgto" disabled={!!dis} title={dis ?? 'Make it an output'} aria-label={`D${i} to output`} onClick={() => void makeOutput(i)}>Output</button>}</>}
    </div>
  );
}
function Lines(w: Where) {
  const p = port.value, no = whyPort('DIGIO'), off = !w.tab && !shown.value.res?.out.mask && !p?.on;
  return (
    <div class="lgwrap row lines">
      <div class="lgbar">
        {!w.tab && <><div><span class="lgl">Port</span><PortSwitch /></div><BusRead w={w} speed /></>}
        {!w.tab && has('DIGOUT') && !!p?.dir && <div><span class="lgl">Pulse</span><NumFld value={pulseUs.value} unit="µs" lo={1} hi={1e6} label="Pulse length" onSet={v => (pulseUs.value = v)} dis={no} /></div>}
        <Notes w={w} />
      </div>
      <div class="lgscroll"><div class="lglines">
        <div class={`lgpins ${w.tab ? 'rec' : ''}`}>{pinNames.value.map((_, i) => <PinRow key={i} i={i} w={w} />)}<div class="lgpad"></div></div>
        <div class="lgtr"><Traces w={w} rows={lineRows} most={60} left={34} />{off && <Connect w={w} />}</div>
      </div></div>
    </div>
  );
}

/* ---------- Decode ---------- */
function rowsOf(d: DecSet): Row[] {
  const r: Row[] = [], line = (p: number) => { if (p >= 0) r.push({ label: `D${p}`, sub: pinNames.value[p]?.trim() || decRole(d, p), pin: p }); };
  if (d.proto === 'UART') { if (d.uart.tx >= 0) { line(d.uart.tx); r.push({ label: 'TX bytes', pin: -1, lane: 0 }); } if (d.uart.rx >= 0) { line(d.uart.rx); r.push({ label: 'RX bytes', pin: -1, lane: 1 }); } }
  else if (d.proto === 'I2C') { line(d.i2c.scl); line(d.i2c.sda); r.push({ label: 'Bytes', pin: -1, lane: 0 }); }
  else { line(d.spi.cs); line(d.spi.sck); if (d.spi.mosi >= 0) { line(d.spi.mosi); r.push({ label: 'MOSI bytes', pin: -1, lane: 0 }); } if (d.spi.miso >= 0) { line(d.spi.miso); r.push({ label: 'MISO bytes', pin: -1, lane: 1 }); } }
  return r;
}
function Setup({ w }: { w: Where }) {
  const d = dec.value, u = d.uart, i = d.i2c, s = d.spi, sp = speedNow(d, shown.value.res?.out), [more, setMore] = useState(false);
  const U = (x: Partial<DecSet['uart']>) => void setBus({ uart: { ...u, ...x } }), I = (x: Partial<DecSet['i2c']>) => void setBus({ i2c: { ...i, ...x } }), S = (x: Partial<DecSet['spi']>) => void setBus({ spi: { ...s, ...x } });
  const pin = (n: string, v: number, set: (v: number) => void, none = false) => <label class="lgp">{n}<Sel v={v} label={`${n} pin`} opts={pinOpts(none)} set={set} /></label>;
  return (
    <div class="lgset">
      <div class="lgbus"><BusRead w={w} /></div>
      {d.proto === 'UART' && <>
        <div class="lgpinset">{pin('TX', u.tx, v => U({ tx: v }), true)}{pin('RX', u.rx, v => U({ rx: v }), true)}</div>
        <Row2 n="Speed"><NumFld value={u.baud} zero="Auto" unit="baud" lo={50} hi={1e6} list={BAUDS} label="Baud" onSet={v => U({ baud: v })} />{!u.baud && <b class="lgfound">{sp ? speedText('UART', sp) : ''}</b>}</Row2>
      </>}
      {d.proto === 'I2C' && <div class="lgpinset">{pin('SDA', i.sda, v => I({ sda: v }))}{pin('SCL', i.scl, v => I({ scl: v }))}</div>}
      {d.proto === 'SPI' && <>
        <div class="lgpinset">{pin('CS', s.cs, v => S({ cs: v }), true)}{pin('SCK', s.sck, v => S({ sck: v }))}
        {pin('MOSI', s.mosi, v => S({ mosi: v }), true)}{pin('MISO', s.miso, v => S({ miso: v }), true)}</div>
      </>}
      {d.proto !== 'UART' && <Row2 n="Speed"><b class="lgfound">{sp ? speedText(d.proto, sp) : ''}</b><span class="mut">{sp ? '' : 'Reads '}up to {speedText(d.proto, CLOCK_MAX)}</span></Row2>}
      {d.proto !== 'I2C' && <Row2 n={d.proto === 'UART' ? 'Frame' : 'Mode'}><button class="dd lgmore" aria-expanded={more} title={more ? 'Fewer settings' : 'More settings'} onClick={() => setMore(!more)}>{shortSet(d)}</button></Row2>}
      {more && d.proto === 'UART' && <>
        <Row2 n="Bits"><Seg v={u.bits} label="Bits" opts={[[7, '7'], [8, '8']]} set={v => U({ bits: v as 7 | 8 })} /><Sel v={u.stop} label="Stop bits" opts={[[1, '1 stop'], [2, '2 stop']]} set={v => U({ stop: v as 1 | 2 })} /></Row2>
        <Row2 n="Parity"><Seg v={u.parity} label="Parity" opts={[['N', 'None'], ['E', 'Even'], ['O', 'Odd']]} set={v => U({ parity: v as 'N' })} /></Row2>
        <Row2 n="Idle level"><Seg v={u.inv ? 'L' : 'H'} label="Idle level" opts={[['H', 'High'], ['L', 'Low']]} set={v => U({ inv: v === 'L' })} /></Row2>
      </>}
      {more && d.proto === 'SPI' && <>
        <Row2 n="Mode"><Seg v={s.mode} label="SPI mode" opts={[[0, '0'], [1, '1'], [2, '2'], [3, '3']]} set={v => S({ mode: v as 0 })} /></Row2>
        <Row2 n="First bit"><Seg v={s.order} label="Bit order" opts={[['MSB', 'MSB'], ['LSB', 'LSB']]} set={v => S({ order: v as 'MSB' })} /></Row2>
        <Row2 n="CS active"><Seg v={s.act} label="CS active" dis={s.cs < 0 ? 'No CS pin.' : undefined} opts={[['LOW', 'Low'], ['HIGH', 'High']]} set={v => S({ act: v as 'LOW' })} /></Row2>
      </>}
      <Row2 n="Show as"><Seg v={d.show} label="Show as" opts={[['text', 'Text'], ['hex', 'Hex']]} set={v => setDec({ show: v })} /></Row2>
    </div>
  );
}
/** The list has a row for each message, or for each byte. */
const LISTS = ['Messages', 'Bytes'] as const;
let listKept: typeof LISTS[number] = 'Messages';
function Decode(w: Where) {
  const d = dec.value, [pick, setPick] = useState<[number, number] | null>(null), [bad, setBad] = useState(false), [work, setWork] = useState(false), [kind, setKind] = useState(listKept);
  const list = shown.value.list, all = list?.items, fault = decFault(d), last = shown.value.res?.out.last ?? 0;
  const rows = useMemo(() => rowsOf(d), [d, pinNames.value]);
  const msgs = useMemo(() => (all && !fault ? messages(d.proto, all, last, d.show === 'hex') : []), [all, d]);
  const mrows = useMemo(() => (kind === 'Messages' ? msgRows(msgs) : []), [msgs, kind]), errs = useMemo(() => (all ? errCount(all) : 0), [all]);
  const mshown = useMemo(() => (bad ? mrows.filter(r => r.err) : mrows), [mrows, bad]);
  // Only the errors: their places in the list.
  const at = useMemo(() => { if (!bad || !all) return null; const o: number[] = []; for (let i = 0; i < all.length; i += 6) if (all[i + 5] & ERR_BITS) o.push(i); return o; }, [all, bad]);
  const n = kind === 'Messages' ? mshown.length : at ? at.length : (all?.length ?? 0) / 6, t00 = w.tab ? zeroOf(w.tab) : 0;
  useEffect(() => setPick(null), [d, w.tab?.id]);
  const tab = w.tab?.id ?? 0, own = useRef<unknown>(null);
  /** A click marks the item on the plot, a Shift-click on another selects the time between the two: as in the Log tab. */
  const mark = (s: number, end: number, text: string, more: boolean) => {
    const t = sampleOf(s) / LOGIC_SPS;
    if (more && pick !== null && pick[0] !== s) { selectStretch(tab, sampleOf(pick[0]) / LOGIC_SPS, t); own.current = mainSel.peek(); return; }
    if (mainSel.peek() && mainSel.peek() === own.current) dropStretch(tab);
    logMark.value = { tab, t, text }; go(s, end);
  };
  /** Puts it in the middle of the plot. `len`: samples to show, else as many as now. */
  const go = (s: number, end: number, len = 0) => {
    setPick([s, end]);
    const v = w.span(); if (!v) return;
    const wide = len ? Math.max(len / LOGIC_SPS, 1e-4) : v[1] - v[0], t = (len ? (s + end) / 2 : s) / LOGIC_SPS;
    if (!w.tab) { liveJump.value = { t1: t + wide / 2, w: wide }; return; }
    const c = w.tab.cap, a = Math.max(c.t0, Math.min(t - wide / 2, c.t1 - wide)); setView(w.tab.id, [a, a + wide]);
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
  const time = (s: number) => timeText(tab, sampleOf(s) / LOGIC_SPS, t => t.toFixed(6));
  const isOn = (s: number) => pick?.[0] === s || inStretch(tab, sampleOf(s) / LOGIC_SPS);
  const row = (r: number) => {
    const i = at ? at[r] : r * 6, a = all!, kind = a[i + 2], val = a[i + 4], e = errText(kind, a[i + 5] & ERR_BITS), byte = kind === K.Data;
    return (
      <div key={r} class={`lgit ${isOn(a[i]) ? 'on' : ''}`} role="button" title={e || 'Double-click: zoom in.'} onClick={e => mark(a[i], a[i + 1], `${time(a[i])} ${byte && d.show !== 'hex' ? charText(val) : itemText(kind, val, 'hex')}`, e.shiftKey)} onDblClick={() => go(a[i], a[i + 1], (a[i + 1] - a[i]) * 14)}>
        <span>{time(a[i])}</span><span class="mut">{laneText(d.proto, a[i + 3])}</span>
        <b>{byte ? (d.show === 'hex' ? hex2(val) : charText(val)) : itemText(kind, val, 'hex')}</b><span class="mut">{byte ? (d.show === 'hex' ? charText(val) : hex2(val)) : ''}</span><span class="bad">{e}</span></div>
    );
  };
  const mrow = (r: number) => {
    const q = mshown[r];
    return (
      <div key={r} class={`lgit msg ${d.proto === 'I2C' ? 'i2c' : ''} ${isOn(q.t0) ? 'on' : ''} ${q.err ? 'err' : ''}`} role="button" title={`${q.main}${q.side ? `\n${q.side}` : ''}`} onClick={e => mark(q.t0, q.t1, `${time(q.t0)} ${q.main}`, e.shiftKey)} onDblClick={() => go(q.t0, q.t1, (q.t1 - q.t0) * 1.5)}>
        <span>{time(q.t0)}</span><span class={`ln l${q.lane}`}>{laneText(d.proto, q.lane)}</span><b>{q.main}</b><span class="mut">{q.err ? <span class="bad">{q.err}</span> : q.side}</span></div>
    );
  };
  /** A click on decoded bytes in the lines: the row of it. */
  const picked = (s: number, lane: number) => {
    if (kind === 'Messages') { const q = mrows.find(m => m.lane === lane && s >= m.t0 - 1 && s <= m.t1); setPick(q ? [q.t0, q.t1] : null); return; }
    for (let i = 0; all && i < all.length; i += 6) if (all[i + 3] === lane && s >= all[i] && s < all[i + 1]) { setPick([all[i], all[i + 1]]); return; }
    setPick(null);
  };
  const where = pick ? kind === 'Messages' ? mshown.findIndex(m => m.t0 === pick[0]) : at ? at.findIndex(i => all![i] === pick[0]) : all ? Array.from({ length: all.length / 6 }, (_, i) => i).find(i => all[i * 6] === pick[0]) ?? -1 : -1 : -1;
  const empty = !w.tab && !reading.value && !shown.value.res?.out.mask;
  return (
    <div class="lgwrap row dec">
      <Setup w={w} />
      <div class="lgmid"><Traces w={w} rows={fault ? [] : rows} most={54} left={72} pick={pick} msgs={msgs} onPick={picked} /><Notes w={w} />{empty && !fault && <Connect w={w} />}</div>
      <div class="lglist">
        <div class="lglh"><span title={list && list.total > LIST_MAX ? `Newest ${LIST_MAX.toLocaleString('en')} of ${list.total.toLocaleString('en')} bytes` : undefined}><Seg v={kind} label="List" opts={LISTS.map(x => [x, x])} set={v => { listKept = v; setKind(v); setPick(null); }} /></span>
          <button class={`chip ${bad ? 'on' : errs ? 'has' : ''}`} aria-pressed={bad} title="Only the errors" onClick={() => setBad(!bad)}>Errors {errs}</button>
          <button class="dtool" disabled={!all?.length || work} title={n ? undefined : 'Nothing decoded yet.'} onClick={() => void csv(false)}>Copy</button><button class="dtool" disabled={!all?.length || work} title={n ? 'Save as CSV' : 'Nothing decoded yet.'} aria-label="Save as CSV" onClick={() => void csv(true)}><Ico n="download" /></button></div>
        {n ? <VList n={n} h={22} row={kind === 'Messages' ? mrow : row} stick={w.follow} show={where} /> : <div class="logempty">{bad && all?.length ? 'No errors.' : 'Nothing decoded yet.'}</div>}
      </div>
    </div>
  );
}
