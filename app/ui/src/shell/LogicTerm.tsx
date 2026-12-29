// The log of the Send view: time, direction, text and hex of the same line. A divider sets how the last two share.
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { link } from '@/state/stream';
import { log, snd, setSnd } from '@/state/logic';
import { SEND_DEF, SPLIT, spaced } from '@/state/logicmath';
import { WORD, logRows, stamp, type Row } from '@/state/loglines';
import { Seg } from './LogicParts';

/** Entries and lines on screen. All of them are in Copy and Save. */
const ENTRIES = 300, ROWS = 600;

const text = (r: Row) => r.parts?.map((p, i) => (p.x === undefined ? p.s : <b key={i} class="lgc">{p.s}</b>));

export function LogicTerm({ no }: { no?: string }) {
  const L = log.value, show = snd.value.show, split = snd.value.split;
  const rows = useMemo(() => logRows(L.slice(-ENTRIES)), [L]);
  const box = useRef<HTMLDivElement>(null), stick = useRef(true), top = useRef(0), held = useRef(false);
  const textHead = useRef<HTMLSpanElement>(null), hexHead = useRef<HTMLSpanElement>(null);
  if (!L.length) stick.current = true;
  const toEnd = () => { const e = box.current; if (e && stick.current && !held.current) e.scrollTop = e.scrollHeight; };
  useEffect(toEnd);
  useEffect(() => {
    const e = box.current!, W = e.ownerDocument.defaultView!, ro = new W.ResizeObserver(toEnd), up = () => { held.current = false; };
    ro.observe(e); W.addEventListener('pointerup', up);
    return () => { ro.disconnect(); W.removeEventListener('pointerup', up); };
  }, []);
  const setSplit = (v: number) => setSnd({ split: Math.max(SPLIT[0], Math.min(SPLIT[1], Math.round(v))) });
  const down = (e: PointerEvent) => {
    if (e.button !== 0) return;
    e.preventDefault();
    const el = e.currentTarget as HTMLElement, W = el.ownerDocument.defaultView!, body = el.ownerDocument.body;
    el.classList.add('on'); body.classList.add('resizing-x');
    const mv = (m: PointerEvent) => {
      const a = textHead.current!.getBoundingClientRect(), b = hexHead.current!.getBoundingClientRect(), gap = b.left - a.right;
      setSplit((m.clientX - a.left - gap / 2) / (b.right - a.left - gap) * 100);
    };
    const up = () => { el.classList.remove('on'); body.classList.remove('resizing-x'); W.removeEventListener('pointermove', mv); W.removeEventListener('pointerup', up); };
    W.addEventListener('pointermove', mv); W.addEventListener('pointerup', up);
  };
  const key = (e: KeyboardEvent) => {
    const d = e.key === 'ArrowRight' ? 2 : e.key === 'ArrowLeft' ? -2 : 0;
    if (!d) return;
    e.preventDefault(); setSplit(split + d);
  };
  /** Beside its text the hex stays on one line: wrapped, it pulled the text lines apart (owner 12-29). A click shows all of it. */
  const [open, setOpen] = useState<ReadonlySet<string>>(new Set());
  const flip = (k: string, el: HTMLElement) => {
    if (el.ownerDocument.defaultView!.getSelection()?.toString() || (!open.has(k) && el.scrollWidth <= el.clientWidth)) return;
    const s = new Set(open); if (!s.delete(k)) s.add(k); setOpen(s);
  };
  const both = show === 'both', cut = L.length > ENTRIES || rows.length > ROWS;
  return (
    <div class="con lglog" ref={box} onPointerDown={() => { held.current = true; }}
      onScroll={e => { const x = e.currentTarget; if (x.scrollHeight - x.scrollTop - x.clientHeight < 24) stick.current = true; else if (x.scrollTop < top.current) stick.current = false; top.current = x.scrollTop; }}>
      <div class={`lggrid ${show}`} style={{ '--a': `${split}fr`, '--b': `${100 - split}fr`, '--s': split / 100 }}>
        <div class="lgh">
          <Seg v={show} label="Log shows" opts={[['text', 'Text'], ['hex', 'Hex'], ['both', 'Both']]} set={v => setSnd({ show: v })} />
          {show !== 'hex' && <span class="t" ref={textHead}>Text</span>}
          {show !== 'text' && <span class="x" ref={hexHead}>Hex</span>}
        </div>
        {no && link.value && <div class="e">{no}</div>}
        {!L.length && !no && <div class="m">Nothing sent yet.</div>}
        {cut && <div class="m">Older lines are in Save.</div>}
        {rows.slice(-ROWS).map((r, i) => {
          const label = r.label && <i>{r.label}</i>;
          // a scan's addresses have no text: they stand as hex in either column
          const hex = spaced(r.bytes), t = show !== 'hex', x = show !== 'text';
          return (
            <div key={r.key} class={`lgent ${r.k}`}>
              <span class="m">{r.head || !i ? stamp(r.at) : ''}</span><span class="d">{r.head || !i ? WORD[r.k] : ''}</span>
              {!r.bytes.length ? <span class="w">{r.label}</span> : <>
                {t && <span class="t">{label}{r.parts ? text(r) : !x && hex}</span>}
                {x && (both ? <span class={`x one ${open.has(r.key) ? 'open' : ''}`} title={open.has(r.key) ? undefined : 'Click for all bytes'} onClick={e => flip(r.key, e.currentTarget)}>{hex}</span> : <span class="x">{!t && label}{hex}</span>)}
              </>}
            </div>
          );
        })}
        {both && <div class="rsz rsz-left lgsplit" role="separator" aria-orientation="vertical" aria-label="Resize Text and Hex" title="Resize Text and Hex" tabIndex={0}
          aria-valuenow={split} aria-valuemin={SPLIT[0]} aria-valuemax={SPLIT[1]} onPointerDown={down as never} onDblClick={() => setSplit(SEND_DEF.split)} onKeyDown={key as never} />}
      </div>
    </div>
  );
}
