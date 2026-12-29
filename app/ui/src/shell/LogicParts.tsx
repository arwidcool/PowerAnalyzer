// Small controls of the Logic tab.
import type { ComponentChildren, RefObject } from 'preact';
import { useEffect, useRef, useState } from 'preact/hooks';

export const Row2 = ({ n, children }: { n: string; children?: ComponentChildren }) => <div class="lgrow"><span>{n}</span><div>{children}</div></div>;
export const Seg = <T extends string | number>({ v, opts, set, dis, label }: { v: T | null; opts: [T, string][]; set: (v: T) => void; dis?: string; label?: string }) => (
  <div class="seg sm" role="group" aria-label={label} title={dis}>{opts.map(([o, n]) => <button key={o} class={v === o ? 'on' : ''} aria-pressed={v === o} disabled={!!dis} onClick={() => set(o)}>{n}</button>)}</div>
);
export const Sel = <T extends string | number>({ v, opts, set, label, dis }: { v: T; opts: [T, string][]; set: (v: T) => void; label: string; dis?: string }) => (
  <span class="dd sel"><select aria-label={label} title={dis ?? label} disabled={!!dis} value={String(v)} onChange={e => { const o = opts.find(x => String(x[0]) === e.currentTarget.value); if (o) set(o[0]); }}>
    {opts.map(([o, n]) => <option key={o} value={String(o)}>{n}</option>)}</select></span>
);
/** A whole number, set with Enter or on leaving the field. `zero`: what 0 is called. */
export function NumFld({ value, unit, lo, hi, onSet, label, zero, list, dis }: { value: number; unit: string; lo: number; hi: number; onSet: (v: number) => void; label: string; zero?: string; list?: number[]; dis?: string }) {
  const shown = value === 0 && zero ? zero : String(value), [txt, setTxt] = useState<string | null>(null);
  const read = (t: string) => { const s = t.trim().toLowerCase(); if (zero && s === zero.toLowerCase()) return 0; const m = /^(\d+(?:\.\d+)?)\s*([km]?)/.exec(s); const v = m ? Math.round(+m[1] * (m[2] === 'k' ? 1e3 : m[2] === 'm' ? 1e6 : 1)) : NaN; return v >= lo && v <= hi ? v : NaN; };
  const bad = txt !== null && isNaN(read(txt)), id = `lg-${label.replace(/\W/g, '')}`;
  const take = () => { if (txt === null) return; const v = read(txt); if (!isNaN(v)) { if (v !== value) onSet(v); setTxt(null); } };
  return (
    <span class={`fld ${bad ? 'bad' : ''}`} title={dis ?? (bad ? `${lo} to ${hi}.` : undefined)}>
      <input value={txt ?? shown} aria-label={label} disabled={!!dis} list={list ? id : undefined} onInput={e => setTxt(e.currentTarget.value)} onFocus={e => e.currentTarget.select()}
        onBlur={() => { take(); setTxt(null); }} onKeyDown={e => { if (e.key === 'Enter') take(); if (e.key === 'Escape') { setTxt(null); e.currentTarget.blur(); } }} />
      {!(value === 0 && zero && txt === null) && <u>{unit}</u>}
      {list && <datalist id={id}>{zero && <option value={zero} />}{list.map(x => <option key={x} value={String(x)} />)}</datalist>}
    </span>
  );
}
export const pinOpts = (none: boolean): [number, string][] => [...(none ? [[-1, 'None'] as [number, string]] : []), ...Array.from({ length: 8 }, (_, i) => [i, `D${i}`] as [number, string])];

/** Rows of one height; only those in sight are made. `stick`: stays at the end while
 *  the end is in sight and the pointer is not over it, so a row does not move away under a click. */
/** `show`: a row brought into sight when it changes. */
export function VList({ n, h, row, stick, box, show = -1 }: { n: number; h: number; row: (i: number) => ComponentChildren; stick?: boolean; box?: RefObject<HTMLDivElement>; show?: number }) {
  const own = useRef<HTMLDivElement>(null), el = box ?? own, [top, setTop] = useState(0), [vh, setVh] = useState(200), end = useRef(true), over = useRef(false);
  useEffect(() => {
    const e = el.current; if (!e) return;
    const W = e.ownerDocument.defaultView!, ro = new W.ResizeObserver(() => setVh(e.clientHeight)); ro.observe(e); setVh(e.clientHeight);
    return () => ro.disconnect();
  }, []);
  useEffect(() => { const e = el.current; if (e && stick && end.current && !over.current) { e.scrollTop = e.scrollHeight; setTop(e.scrollTop); } }, [n, stick, vh]);
  useEffect(() => { const e = el.current; if (!e || show < 0 || (show * h >= e.scrollTop && (show + 1) * h <= e.scrollTop + e.clientHeight)) return; end.current = false; e.scrollTop = Math.max(0, (show + 0.5) * h - e.clientHeight / 2); setTop(e.scrollTop); }, [show]);
  const a = Math.max(0, Math.min(Math.floor(top / h), n - 1) - 4), b = Math.min(n, a + Math.ceil(vh / h) + 9), out = [];
  for (let i = a; i < b; i++) out.push(row(i));
  return (
    <div class="lgv" ref={el} tabIndex={0} onPointerEnter={() => (over.current = true)} onPointerLeave={() => (over.current = false)} onScroll={e => { const t = e.currentTarget; if (!over.current || t.scrollTop !== top) end.current = t.scrollHeight - t.scrollTop - t.clientHeight < h * 1.5; setTop(t.scrollTop); }}>
      <div style={{ height: `${n * h}px`, position: 'relative' }}><div style={{ position: 'absolute', left: 0, right: 0, top: `${a * h}px` }}>{out}</div></div>
    </div>
  );
}
