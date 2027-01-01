// Calibrate, connected meter: how it is connected, what it speaks, and a test that shows its raw answer. Where the page
// has no way to a meter, the helper of the Python package gives it one: the line to run stands here.
import { useEffect, useState } from 'preact/hooks';
import { showToast } from '@/state/ui';
import { link } from '@/state/stream';
import { copyText } from '@/state/clip';
import { connectMeter, dropMeter, meter, meterCfg, setCfg, troubleOf } from '@/state/meter';
import { BAUDS, byCommand, FRAMES, pickSet, SETS, setOf, type Eol, type MeterCfg, type SetId, type Way } from '@/state/metersets';
import { helper, helperHere, webSerial, type Ports } from '@/state/meterwire';
import { digitsOf, type Kind } from '@/state/meterread';
import { errText, show } from '@/state/calreport';
import { saveBytes } from '@/link/desktop';
import helperPy from '@/assets/pa_meter.py?raw';

interface Tested { kind: Kind; raw: string; text: string; bad: boolean }

export function MeterSetup() {
  const c = meterCfg.value, set = setOf(c.set), web = !!webSerial();
  const [here, setHere] = useState<boolean | null>(null), [ports, setPorts] = useState<Ports | null>(null), [busy, setBusy] = useState(''), [err, setErr] = useState(''), [tests, setTests] = useState<Tested[]>([]), [more, setMore] = useState(false);
  useEffect(() => { void helperHere().then(setHere); }, []);
  const ways: [Way, string][] = [...(web ? [['web', 'USB or serial'] as [Way, string]] : here ? [['serial', 'USB or serial'] as [Way, string]] : []), ...(here ? [['net', 'Network'], ['visa', 'VISA']] as [Way, string][] : [])];
  const way = ways.some(w => w[0] === c.way) ? c.way : ways[0]?.[0];
  const list = () => { if (way === 'serial' || way === 'visa') void helper<Ports>('ports', { way }).then(setPorts, e => setErr((e as Error).message)); };
  useEffect(() => { setErr(''); list(); }, [way, here]);
  const put = (p: Partial<MeterCfg>) => { void dropMeter(); setTests([]); setErr(''); setCfg({ ...meterCfg.peek(), ...p }); };
  if (here === null) return <p class="mut">Looking for the meter helper.</p>;
  if (!way) return <NoWay />;

  const found = way === 'visa' ? ports?.visa : ports?.serial, missing = way === 'visa' ? ports?.noVisa : ports?.noSerial, port = found?.some(p => p.id === c.port) ? c.port : found?.[0]?.id ?? '';
  const ready = way === 'web' || (way === 'net' ? !!c.host.trim() : !!port), auto = byCommand(c);
  const test = async () => {
    setErr(''); setTests([]); setBusy('Connecting');
    try {
      const m = await connectMeter({ ...c, way, port }), out: Tested[] = [];
      setBusy('Reading');
      // A meter with a dial stands where the user left it. The other one shows both.
      for (const kind of (auto ? ['V', 'A'] : ['V']) as Kind[]) {
        const { raw, reading: r } = await m.one(kind), wrong = auto ? troubleOf(raw, r, kind) : troubleOf(raw, r, r?.unit === 'A' ? 'A' : 'V'), k: Kind = r?.unit === 'A' || r?.unit === 'V' ? r.unit : kind;
        const d = r && !wrong ? digitsOf(r.value, r.step) : null;
        out.push({ kind: k, raw: raw.trim() || 'Nothing', bad: !!wrong && !r?.over, text: wrong ?? `${show(r!.value, k)}, steps of ${errText(r!.step, k).slice(1)}${d && d >= 3 ? `, ${d} digits` : ''}` });
      }
      setTests(out);
      if (out.some(t => t.bad)) await dropMeter(); else setCfg({ ...meterCfg.peek(), way, port });
    } catch (e) { setErr((e as Error).message); await dropMeter(); } finally { setBusy(''); }
  };
  const area = (k: 'init' | 'volts' | 'amps' | 'read' | 'end', name: string) => <><span>{name}</span><textarea class="input" rows={Math.max(2, c[k].split('\n').length)} spellcheck={false} value={c[k]} aria-label={name} onInput={e => put({ [k]: (e.target as HTMLTextAreaElement).value })} /></>;
  const val = (e: Event) => (e.target as HTMLInputElement | HTMLSelectElement).value;
  return (
    <>
      <div class="form">
        <span>Connection</span><div class="seg" role="group" aria-label="Connection">{ways.map(([k, t]) => <button key={k} class={way === k ? 'on' : ''} aria-pressed={way === k} onClick={() => put({ way: k })}>{t}</button>)}</div>
        <span>Meter</span><select class="input" aria-label="Meter" value={c.set} onChange={e => { void dropMeter(); setTests([]); setCfg(pickSet(meterCfg.peek(), val(e) as SetId)); if (val(e) === 'other') setMore(true); }}>{SETS.map(s => <option key={s.id} value={s.id}>{s.name}: {s.of}</option>)}</select>
        {(way === 'serial' || way === 'visa') && <><span>{way === 'visa' ? 'Instrument' : 'Port'}</span><div class="row"><select class="input" aria-label="Port" value={port} disabled={!found?.length} onChange={e => put({ port: val(e) })}>{found?.length ? found.map(p => <option key={p.id} value={p.id}>{p.name === p.id ? p.id : `${p.id}: ${p.name}`}</option>) : <option>None found</option>}</select><button class="btn2" onClick={list}>Refresh</button></div></>}
        {way === 'net' && <><span>Address</span><div class="row"><input class="input" value={c.host} placeholder="192.168.1.60" aria-label="Address of the meter" spellcheck={false} onInput={e => put({ host: val(e) })} /><span class="fld"><input value={c.tcp} inputMode="numeric" aria-label="Port of the meter" onInput={e => { const n = Number(val(e)); if (n > 0 && n < 65536) put({ tcp: n }); }} /><u>port</u></span></div></>}
        {(way === 'web' || way === 'serial') && <><span>Baud rate</span><div class="row"><select class="input" aria-label="Baud rate" value={c.baud} onChange={e => put({ baud: Number(val(e)) })}>{[...new Set([...BAUDS, c.baud])].map(b => <option key={b} value={b}>{b}</option>)}</select><select class="input" aria-label="Data bits, parity, stop bits" value={c.frame} onChange={e => put({ frame: val(e) })}>{FRAMES.map(f => <option key={f}>{f}</option>)}</select></div></>}
      </div>
      {missing && <div class="warnbox" style="margin-top:12px">{missing}</div>}
      <button class="foldb" aria-expanded={more} onClick={() => setMore(!more)}>{more ? '▾' : '▸'} Commands</button>
      {more && <div class="form">{area('init', 'At the start')}{area('volts', 'Set DC volts')}{area('amps', 'Set DC amps')}{area('read', 'One reading')}{area('end', 'At the end')}
        <span>Line end</span><div class="seg" role="group" aria-label="Line end">{(['lf', 'cr', 'crlf'] as Eol[]).map(x => <button key={x} class={c.eol === x ? 'on' : ''} aria-pressed={c.eol === x} onClick={() => put({ eol: x })}>{x.toUpperCase()}</button>)}</div>
        <span></span><span class="mut">One command a line. {'{A}'} is the largest current to come. No reading command: the meter sends by itself.</span></div>}
      <div class="row" style="display:flex;gap:12px;align-items:center;margin-top:6px"><button class="btn2" disabled={!ready || !!busy} onClick={() => void test()}>{busy || 'Test'}</button><span class={meter.value ? 'good' : 'mut'} role="status">{meter.value ? 'The meter answers.' : err ? '' : `${set.name}, not tested yet.`}</span></div>
      {err && <div class="warnbox bad" role="alert" style="margin-top:12px">{err}</div>}
      {tests.map((t, i) => <div class="raw" key={i}><span>Answer</span><b>{t.raw}</b><span>Understood</span><b class={t.bad ? 'bad' : ''}>{t.text}</b></div>)}
    </>
  );
}

/** The page cannot reach a meter: the helper, in three steps. */
function NoWay() {
  const where = link.value?.where ?? '', cmd = `python pa_meter.py ${where && !/^(demo|localhost)/i.test(where) ? where : '<unit address>'}`;
  return (
    <>
      <p>A browser lets this page reach no meter. A small helper on your PC does it. It needs Python.</p>
      <ol class="todo">
        <li><span>Save the helper. <button class="btn2" style="margin-left:8px" onClick={() => void saveBytes(new TextEncoder().encode(helperPy), 'pa_meter.py', { name: 'Python', ext: 'py' }).then(n => n && showToast('Helper saved.', 2000, { kind: 'ok' }))}>Save</button></span></li>
        <li>Run this line in its folder.</li>
      </ol>
      <div class="cmd"><input class="input" readOnly value={cmd} aria-label="Command" onFocus={e => (e.target as HTMLInputElement).select()} /><button class="btn2" onClick={() => void copyText(cmd).then(ok => ok && showToast('Copied.', 1500, { kind: 'ok' }))}>Copy</button></div>
      <ol class="todo" style="counter-reset:todo 2"><li>It opens this page again. Calibrate there.</li></ol>
    </>
  );
}
