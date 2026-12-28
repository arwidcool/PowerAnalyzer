// Send view of the Logic tab: one bus, its settings, a terminal and saved commands. Nothing goes out without a press:
// repeat starts with its button and stops with the view, the bus, the link or the port.
import { useEffect, useRef, useState } from 'preact/hooks';
import { link } from '@/state/stream';
import { showToast } from '@/state/ui';
import { copyText } from '@/state/clip';
import { saveBytes } from '@/link/desktop';
import { snd, setSnd, saved, SAVED_MAX, port, conf, whyPort, ready, release, transfer, useUart, freeBus, note, log, found, type Entry, type I2cOp, type Saved } from '@/state/logic';
import { BAUD, ENDS, EVERY_MIN, I2C_HZ, MAX_BYTES, SPI_HZ, PROTOS, asText, cmd, hex2, parseAddr, parseHex, parseText, spaced, speedText, type Proto, type SendSet } from '@/state/logicmath';
import { Ico } from './icons';
import { NumFld, Row2, Seg, Sel } from './LogicParts';
import { PortSwitch } from './LogicPanel';

const WIRES: Record<Proto, string[]> = {
  UART: ['D6 TX to target RX', 'D7 RX to target TX'], I2C: ['D4 to SDA', 'D5 to SCL'], SPI: ['D0 to CS', 'D1 to SCK', 'D2 to MISO', 'D3 to MOSI'],
};
const history: string[] = [];
const stamp = (t: number) => `${new Date(t).toTimeString().slice(0, 8)}.${String(t % 1000).padStart(3, '0')}`;
const WORD: Record<Entry['k'], string> = { sent: 'Sent', got: 'Got', err: 'Error', note: '' };
const plain = (e: Entry) => [stamp(e.at), e.bus, WORD[e.k], e.bytes.length ? spaced(e.bytes) : '', e.bytes.length && !(e.bus === 'I2C' && e.text === 'Addresses found') ? asText(e.bytes) : '', e.text ?? ''].join('\t');
const addNote = (k: Entry['k'], b: number[], t?: string) => note(k, 'UART', b, t);

/** What an entry sends: commands, bytes for the log, how to read the answer. Throws an EntryError. */
function build(c: Omit<Saved, 'name'>): Parameters<typeof transfer> {
  const bytes = () => (c.as === 'hex' ? parseHex(c.text) : parseText(c.text));
  const some = () => { const b = bytes(); if (!b.length) throw new Error('Nothing to send.'); return b; };
  if (c.proto === 'UART') { const b = [...bytes(), ...ENDS[c.end]]; if (!b.length) throw new Error('Nothing to send.'); return ['UART', cmd.uartWrite(b), b, 'none']; }
  if (c.proto === 'SPI') { const b = some(); return ['SPI', [cmd.spi(b)], b, 'bytes']; }
  const a = parseAddr(c.addr), at = hex2(a);
  if (c.op === 'read') return ['I2C', [cmd.i2cRead(a, c.n)], [], 'bytes', `${at} read ${c.n}`];
  const b = some();
  return c.op === 'write' ? ['I2C', [cmd.i2cWrite(a, b)], b, 'none', `${at} write`] : ['I2C', [cmd.i2cWriteRead(a, c.n, b)], b, 'bytes', `${at} write then read ${c.n}`];
}

export function LogicSend() {
  const s = snd.value, b = s.proto, p = port.value, mine = p?.mode === b, u = s.uart, sp = s.spi;
  const [txt, setTxt] = useState(''), [op, setOp] = useState<I2cOp>('write'), [bad, setBad] = useState<string | null>(null), [name, setName] = useState(''), [rep, setRep] = useState(0), [busy, setBusy] = useState(false);
  const at = useRef(history.length), box = useRef<HTMLDivElement>(null), stick = useRef(true), top = useRef(0);
  const no = whyPort('DIGBUS') ?? (!link.value ? 'No instrument.' : !p ? 'Not read.' : !p.on ? 'The port is off.' : undefined);
  useUart(addNote);
  const L = log.value;
  useEffect(() => { const e = box.current; if (e && stick.current) e.scrollTop = e.scrollHeight; });
  const now = (): Omit<Saved, 'name'> => ({ proto: b, as: s.as, text: txt, end: s.end, op, addr: s.i2c.addr, n: s.i2c.n });
  const go = async (c: Omit<Saved, 'name'>) => {
    let t: Parameters<typeof transfer>;
    try { t = build(c); setBad(null); } catch (e) { setBad((e as Error).message); return false; }
    setBusy(true); try { return await transfer(...t); } finally { setBusy(false); }
  };
  const send = () => {
    if (no || busy) return;
    if (txt && history[history.length - 1] !== txt) history.push(txt);
    at.current = history.length;
    void go(now());
  };
  // Repeat: the entry as it was when it started, or the saved ones in turn. The next one waits for the last to end.
  const what = useRef<Omit<Saved, 'name'>[]>([]), turn = useRef(0);
  useEffect(() => { if (no) setRep(0); }, [no]);
  useEffect(() => { setRep(0); setBad(null); }, [b]);
  useEffect(() => {
    if (!rep) return;
    let t = 0, on = true;
    const one = async () => { const t0 = performance.now(); const c = what.current[turn.current++ % Math.max(1, what.current.length)]; if (c) { let x; try { x = build(c); } catch (e) { setBad((e as Error).message); setRep(0); return; } await transfer(...x); } if (on) t = window.setTimeout(one, Math.max(0, snd.peek().every - (performance.now() - t0))); };
    void one();
    return () => { on = false; clearTimeout(t); };
  }, [rep]);
  const start = (c: Omit<Saved, 'name'>[], as: number) => { if (rep) { setRep(0); return; } try { c.forEach(build); setBad(null); } catch (e) { setBad((e as Error).message); return; } what.current = c; turn.current = 0; setRep(as); };
  const repeat = () => start([now()], 1), repeatAll = () => start(saved.peek(), 2);
  const keep = () => {
    const n = name.trim(); try { build(now()); } catch (e) { setBad((e as Error).message); return; }
    const x = { ...now(), name: n }, has = saved.value.some(q => q.name === n);
    if (!has && saved.value.length >= SAVED_MAX) { showToast(`${SAVED_MAX} commands at most.`, 3000, { kind: 'error' }); return; }
    saved.value = has ? saved.value.map(q => (q.name === n ? x : q)) : [...saved.value, x]; setName('');
  };
  const load = (c: Saved) => { setSnd({ proto: c.proto, as: c.as, end: c.end, i2c: { ...s.i2c, addr: c.addr || s.i2c.addr, n: c.n } }); setOp(c.op); setTxt(c.text); setBad(null); };
  const real = conf.value[b], set = real ? Number(real.split(',')[0]) : NaN, same = real !== undefined && isFinite(set);
  const saveLog = async () => { const f = await saveBytes(new TextEncoder().encode(L.map(plain).join('\n') + '\n'), 'logic-log.txt', { name: 'Text', ext: 'txt' }); if (f) showToast(`Saved ${f.split(/[\\/]/).pop()}.`, 3000, { kind: 'ok' }); };
  const setU = (x: Partial<SendSet['uart']>) => setSnd({ uart: { ...u, ...x } }), setP = (x: Partial<SendSet['spi']>) => setSnd({ spi: { ...sp, ...x } }), setI = (x: Partial<SendSet['i2c']>) => setSnd({ i2c: { ...s.i2c, ...x } });
  const needText = b !== 'I2C' || op !== 'read';
  return (
    <div class="lgwrap row">
      <div class="lgset">
        <Row2 n="Bus"><Seg v={b} label="Bus" opts={PROTOS.map(x => [x, x])} set={v => setSnd({ proto: v })} /><span class="lgl">Port</span><PortSwitch /></Row2>
        {b === 'UART' && <>
          <Row2 n="Speed"><NumFld value={u.baud} unit="baud" lo={BAUD[0]} hi={BAUD[1]} list={[9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600, 1_000_000, 2_000_000, 3_000_000]} label="Baud" onSet={v => setU({ baud: v })} /></Row2>
          <Row2 n="Frame"><Seg v={u.bits} label="Bits" opts={[[7, '7'], [8, '8']]} set={v => setU({ bits: v as 8 })} /><Sel v={u.parity} label="Parity" opts={[['N', 'No parity'], ['E', 'Even'], ['O', 'Odd']]} set={v => setU({ parity: v as 'N' })} /><Sel v={u.stop} label="Stop bits" opts={[[1, '1 stop'], [2, '2 stop']]} set={v => setU({ stop: v as 1 })} /></Row2></>}
        {b === 'I2C' && <Row2 n="Speed"><NumFld value={s.i2c.hz} unit="Hz" lo={I2C_HZ[0]} hi={I2C_HZ[1]} list={[10_000, 100_000, 400_000, 1_000_000]} label="I2C clock" onSet={v => setI({ hz: v })} /></Row2>}
        {b === 'SPI' && <>
          <Row2 n="Speed"><NumFld value={sp.hz} unit="Hz" lo={SPI_HZ[0]} hi={SPI_HZ[1]} list={[1_000_000, 6_250_000, 12_500_000, 25_000_000, 50_000_000]} label="SPI clock" onSet={v => setP({ hz: v })} /></Row2>
          <Row2 n="Mode"><Seg v={sp.mode} label="SPI mode" opts={[[0, '0'], [1, '1'], [2, '2'], [3, '3']]} set={v => setP({ mode: v as 0 })} /><Seg v={sp.order} label="Bit order" opts={[['MSB', 'MSB'], ['LSB', 'LSB']]} set={v => setP({ order: v as 'MSB' })} /></Row2>
          <Row2 n="CS active"><Seg v={sp.cs} label="CS active" opts={[['LOW', 'Low'], ['HIGH', 'High'], ['NONE', 'None']]} set={v => setP({ cs: v as 'LOW' })} /></Row2></>}
        <Row2 n="Really set"><b class={same ? '' : 'mut'}>{same ? speedText(b, set) : 'Not set yet'}</b></Row2>
        <Row2 n="Pins">{mine ? <button class="mini-btn" disabled={!!no} title={no} onClick={() => void release()}>Free the pins</button>
          : <button class="mini-btn" disabled={!!no} title={no} onClick={() => void ready(b).catch(e => showToast((e as Error).message, 5000, { kind: 'error' }))}>Use the pins</button>}<span class="mut">{mine ? 'In use' : 'Free'}</span></Row2>
      </div>
      <div class="lgmid lgterm">
        <div class="lgwire"><b>Connect</b>{WIRES[b].map(x => <span key={x}>{x}</span>)}<span>GND to GND</span><span>3.3 to 5.5 V to VCC_EXT</span></div>
        <div class="con lglog" ref={box} onScroll={e => { const x = e.currentTarget; if (x.scrollHeight - x.scrollTop - x.clientHeight < 24) stick.current = true; else if (x.scrollTop < top.current) stick.current = false; top.current = x.scrollTop; }}>
          {no && link.value && <div class="e">{no}</div>}
          {!L.length && !no && <div class="m">Nothing sent yet.</div>}
          {L.length > 300 && <div class="m">Older lines are in Save.</div>}
          {L.slice(-300).map(e => <div key={e.id} class={`lgent ${e.k}`}><span class="m">{stamp(e.at)}</span><span class="d">{WORD[e.k]}</span><span class="x">{e.text && <i>{e.text}</i>}{e.bytes.length ? spaced(e.bytes) : ''}</span>
            <span class="t">{e.bytes.length && e.text !== 'Addresses found' ? asText(e.bytes) : ''}</span></div>)}
        </div>
        {b === 'I2C' && <div class="lgin">
          <span class="lgl">Address</span><span class="fld"><input class="ad" value={s.i2c.addr} aria-label="Address" spellcheck={false} onInput={e => setI({ addr: e.currentTarget.value.slice(0, 7) })} /><u>hex</u></span>
          <Seg v={op} label="Transfer" opts={[['write', 'Write'], ['read', 'Read'], ['wrrd', 'Write then read']]} set={v => setOp(v as I2cOp)} />
          {op !== 'write' && <NumFld value={s.i2c.n} unit="bytes" lo={1} hi={MAX_BYTES} label="Bytes to read" onSet={v => setI({ n: v })} />}
          <button class="mini-btn" disabled={!!no || busy} title={no} onClick={() => void transfer('I2C', ['DIG:I2C:SCAN?'], [], 'scan', 'Scan')}>Scan</button>
          <button class="mini-btn" disabled={!!no || busy} title={no} onClick={() => void freeBus()}>Free the bus</button>
          {found.value?.map(a => <button key={a} class={`chip ${parseInt(s.i2c.addr, 16) === a ? 'on' : ''}`} onClick={() => setI({ addr: hex2(a) })}>{hex2(a)}</button>)}
        </div>}
        <div class="lgin">
          <Seg v={s.as} label="Entry" opts={[['text', 'Text'], ['hex', 'Hex']]} set={v => { setSnd({ as: v }); setBad(null); }} />
          <input class={`lgtxt ${bad ? 'bad' : ''}`} value={txt} disabled={!needText} spellcheck={false} aria-label="Bytes to send" placeholder={!needText ? 'Nothing to write' : s.as === 'hex' ? '9F 00 00' : 'Text'} onInput={e => { setTxt(e.currentTarget.value); setBad(null); }}
            onKeyDown={e => {
              if (e.key === 'Enter') send();
              if (e.key === 'ArrowUp') { e.preventDefault(); if (at.current > 0) setTxt(history[--at.current]); }
              if (e.key === 'ArrowDown') { e.preventDefault(); at.current = Math.min(history.length, at.current + 1); setTxt(history[at.current] ?? ''); }
            }} />
          {b === 'UART' && <Sel v={s.end} label="Line end" opts={[['', 'No line end'], ['LF', 'LF'], ['CR', 'CR'], ['CRLF', 'CR LF']]} set={v => setSnd({ end: v as '' })} />}
          <button class="mini-btn pri" disabled={!!no || busy || !!rep} title={no} onClick={send}>Send</button>
          <span class="lgl">Every</span><NumFld value={s.every} unit="ms" lo={EVERY_MIN} hi={3_600_000} label="Repeat every" onSet={v => setSnd({ every: v })} />
          <button class={`mini-btn ${rep ? 'lgon' : ''}`} disabled={!!no} title={no} onClick={repeat}>{rep ? 'Stop' : 'Repeat'}</button>
        </div>
        {bad && <div class="lgbad" role="alert">{bad}</div>}
      </div>
      <div class="lglist">
        <div class="lglh"><span>Log</span><button class="dtool" disabled={!L.length} onClick={() => (log.value = [])}>Clear</button>
          <button class="dtool" disabled={!L.length} title={L.length ? undefined : 'Nothing sent yet.'} onClick={() => void copyText(L.map(plain).join('\n')).then(ok => { if (ok) showToast(`Copied ${L.length} lines.`, 2500, { kind: 'ok' }); })}>Copy</button>
          <button class="dtool" disabled={!L.length} title="Save the log" aria-label="Save the log" onClick={() => void saveLog()}><Ico n="download" /></button></div>
        <div class="lglh sub"><span>Saved commands</span><button class={`dtool ${rep === 2 ? 'on' : ''}`} disabled={!!no || (!rep && !saved.value.length)} title={no ?? (saved.value.length ? 'All of them in turn' : 'None yet.')} onClick={repeatAll}>{rep === 2 ? 'Stop' : 'Repeat all'}</button></div>
        <div class="lgsv">{saved.value.map(c => (
          <div key={c.name} class="lgcmd"><button class="nm" title={c.text || c.op} onClick={() => load(c)}><b>{c.name}</b><span>{c.proto}</span></button>
            <button class="mini-btn" disabled={!!no || busy || !!rep} title={no} aria-label={`Send ${c.name}`} onClick={() => { load(c); void go(c); }}>Send</button>
            <button class="dtool" aria-label={`Delete ${c.name}`} title="Delete" onClick={() => { const was = saved.value; saved.value = was.filter(q => q !== c); showToast(`Deleted ${c.name}.`, 5000, { action: { label: 'Undo', run: () => (saved.value = was) } } as never); }}>×</button></div>))}
          {!saved.value.length && <div class="mut">None yet.</div>}</div>
        <div class="lgin"><span class="fld nmf"><input value={name} placeholder="Name" maxLength={24} aria-label="Command name" onInput={e => setName(e.currentTarget.value)} onKeyDown={e => { if (e.key === 'Enter' && name.trim()) keep(); }} /></span><button class="mini-btn" disabled={!name.trim()} title={name.trim() ? undefined : 'Type a name.'} onClick={keep}>Save</button></div>
      </div>
    </div>
  );
}
