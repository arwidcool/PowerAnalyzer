// The Console dock tab, from the approved mockup (11-console): SCPI lines to the unit and their answers, or the unit's
// own text console. Lines an agent sends show here too (state/agent.ts).
import { useEffect, useRef, useState } from 'preact/hooks';
import { link } from '@/state/stream';
import { refresh, why } from '@/state/unit';
import { parseLine } from '@/state/scpi';
import { maxOf } from '@/state/limits';
import { viewOnly } from '@/state/viewonly';
import { conLines, conAdd, type Line } from '@/state/conlog';
import { desk } from '@/link/desktop';
import { copyText } from '@/state/clip';
import { showToast } from '@/state/ui';
import { pythonOf } from '@/state/pycopy';
import { note, runShort, useUart, type Entry } from '@/state/logic';
import { SHORT_HELP, shortForm, spaced } from '@/state/logicmath';
import { joins, lineSpans, partsText, textParts } from '@/state/loglines';

/** Why the unit's text console cannot be used. Its commands pass no limit check, so a device limit closes it. */
const whyNoText = () => (link.value?.kind !== 'desktop' ? 'Needs the desktop app and a unit.' : viewOnly.value ? 'View only.'
  : maxOf('V') !== null || maxOf('I') !== null ? 'Not with a device limit.' : undefined);

/** Bytes from the UART, once a short form has used it. */
/** The last line from the UART: it goes on when the next piece does. */
let tail: { line: Line; bytes: number[]; at: number } | null = null;
function uartIn(k: Entry['k'], b: number[], t?: string) {
  note(k, 'UART', b, t);
  if (t !== undefined || !b.length) { conAdd(k === 'err' ? 'e' : 'a', t ?? ''); return; }
  const now = Date.now(), L = conLines.peek();
  if (tail && L[L.length - 1] === tail.line && joins(tail.bytes, b[0], now - tail.at)) { b = [...tail.bytes, ...b]; conLines.value = L.slice(0, -1); }
  for (const [a, end, next] of lineSpans(b)) {
    conAdd('a', `uart < ${partsText(textParts(b.slice(a, end)))}  ${spaced(b.slice(a, next))}`);
    tail = { line: conLines.peek()[conLines.peek().length - 1], bytes: b.slice(a, next), at: now };
  }
}
const Listen = () => { useUart(uartIn); return null; };

export function Console() {
  const lines = conLines.value, noText = whyNoText();
  const [mode, setMode] = useState<'scpi' | 'text'>('scpi');
  const text = mode === 'text' && !noText;
  const [txt, setTxt] = useState('');
  const [uart, setUart] = useState(false);
  const hist = useRef<string[]>([]), at = useRef(0), end = useRef<HTMLDivElement>(null);
  useEffect(() => { const e = end.current; if (e) e.scrollTop = e.scrollHeight; }, [lines]);
  useEffect(() => {
    if (!text) return;
    let part = '';
    const t = setInterval(async () => {
      const got = await desk<string>('console_pull').catch(() => '');
      if (!got) return;
      // LF, CR LF or CR ends a line; a CR at the very end waits for its LF. Colour codes are left out.
      const rows = (part + got).split(/\r\n|\n|\r(?!$)/);
      part = rows.pop() ?? '';
      for (const s of rows) conAdd('a', s.replace(/\x1b\[[0-9;:]*m/g, ''));
    }, 150);
    return () => clearInterval(t);
  }, [text]);
  const run = async () => {
    const q = txt.trim(); if (!q || !link.value) return;
    hist.current.push(q); at.current = hist.current.length; setTxt('');
    // short forms and the text console are not SCPI
    conAdd('q', `> ${q}`, text || /^(help|\?)$/i.test(q) || shortForm(q) ? undefined : q);
    try {
      if (text) { await desk('console_send', { line: q }); setTimeout(() => void refresh(), 500); return; }
      if (/^(help|\?)$/i.test(q)) { conAdd('m', why('DIGBUS') ? 'Type a SCPI command, such as MEAS:VOLT?' : `Short forms: ${SHORT_HELP.join(', ')}`); return; }
      const s = shortForm(q);
      if (s) { await runShort(s, conAdd); if (s.bus === 'UART') setUart(true); return; }
      const a = await link.value.scpi(q);
      if (a) conAdd('a', a);
    } catch (e) { conAdd('e', (e as Error).message); }
    if (!/^\s*(help|\?|uart|i2c|spi)\b/i.test(q) && parseLine(q).some(c => !c.query)) refresh();
  };
  const sent = lines.flatMap(l => (l.scpi === undefined ? [] : [l.scpi]));
  const python = () => void copyText(pythonOf(sent)).then(ok => ok && showToast('Python copied.', 1500, { kind: 'ok' }));
  return (
    <div style="display:flex;flex-direction:column;flex:1;min-width:0">
      <div class="con" style="overflow:auto" ref={end}>{uart && <Listen />}{lines.map((l, i) => <div class={l.k} key={i}>{l.s}</div>)}</div>
      <div class="conin">
        <div class="seg sm"><button class={text ? '' : 'on'} onClick={() => setMode('scpi')}>SCPI</button><button class={text ? 'on' : ''} disabled={!!noText} title={noText} onClick={() => setMode('text')}>Console</button></div>
        <span style="color:var(--accent-text)">&gt;</span>
        <input class="mono" style="flex:1;border:0;background:transparent;color:var(--text);outline:none;font-size:12px" value={txt}
          title={text ? undefined : why('DIGBUS') ? 'SCPI' : 'SCPI, or: uart hello, i2c scan, spi 9F 00 00'} disabled={!link.value} onInput={e => setTxt((e.target as HTMLInputElement).value)}
          onKeyDown={e => {
            if (e.key === 'Enter') run();
            if (e.key === 'ArrowUp' && at.current > 0) setTxt(hist.current[--at.current]);
            if (e.key === 'ArrowDown') { at.current = Math.min(hist.current.length, at.current + 1); setTxt(hist.current[at.current] ?? ''); }
          }} />
        <span style="margin-left:auto;color:var(--muted);font-family:var(--font-sans)">{text || why('DIGBUS') ? 'Up for history.' : 'Type help for short forms. Up for history.'}</span>
        <button class="dtool" disabled={!sent.length} title={sent.length ? 'The SCPI lines sent, as a script' : 'Send a SCPI line first.'} onClick={python}>Copy as Python</button>
        <button class="dtool" onClick={() => (conLines.value = [])}>Clear</button>
      </div>
    </div>
  );
}
