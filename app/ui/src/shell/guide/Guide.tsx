// The guide: the manual's text with contents, search, links, back and forward, find and pictures. One view for the
// three places it is shown in (state.ts). Its styles come with its text.
import { useEffect, useLayoutEffect, useMemo, useRef, useState } from 'preact/hooks';
import { loadGuide, picture } from './data';
import { plain, search, resolveId, type GuideLib, type GuideUnit, type Hit } from './lib';
import { guideEsc, guideNav, guideGo, guideBack, guideForward, canBack, canForward, guideQuery, guidePlace, closeGuide, setGuidePlace, type GuidePlace } from './state';
import { showMe } from './showme';
import { Ico, type IconName } from '../icons';

const esc = (s: string) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
const KIND: Record<string, string> = { tutorial: 'Tutorial', howto: 'How-to', explanation: 'Explanation', reference: 'Reference', lookup: 'Look-up' };
function mark(text: string, q: string): string {
  const t = q.toLowerCase().split(/\s+/).filter(Boolean); if (!t.length) return esc(text);
  return text.split(new RegExp(`(${t.map(x => x.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('|')})`, 'ig')).map((p, i) => (i % 2 ? `<mark>${esc(p)}</mark>` : esc(p))).join('');
}
/** Where `q` is in the text. Painted by the browser's highlights, so the text itself stays as it is. */
function ranges(root: HTMLElement, q: string): Range[] {
  const out: Range[] = [], ql = q.toLowerCase(); if (!ql) return out;
  const d = root.ownerDocument, w = d.createTreeWalker(root, 4);
  for (let n = w.nextNode() as Text | null; n && out.length < 3000; n = w.nextNode() as Text | null) {
    if (n.parentElement?.closest('caption')) continue;
    const t = n.data.toLowerCase();
    for (let i = t.indexOf(ql); i >= 0; i = t.indexOf(ql, i + ql.length)) { const r = d.createRange(); r.setStart(n, i); r.setEnd(n, i + ql.length); out.push(r); }
  }
  return out;
}
interface Paint { set(k: string, h: unknown): void; delete(k: string): void }

export function GuideView({ place }: { place: GuidePlace }) {
  const [lib, setLib] = useState<GuideLib | null>(null), [err, setErr] = useState(''), [note, setNote] = useState('');
  const root = useRef<HTMLElement>(null), main = useRef<HTMLDivElement>(null), art = useRef<HTMLElement>(null);
  const [find, setFind] = useState<string | null>(null), [cur, setCur] = useState(0), [count, setCount] = useState(0), found = useRef<Range[]>([]);
  const q = guideQuery.value, nav = guideNav.value;
  const load = () => { setErr(''); loadGuide().then(l => {
    if (!document.getElementById('guide-css')) { const s = document.createElement('style'); s.id = 'guide-css'; s.textContent = l.css; document.head.append(s); }
    setLib(l);
  }, e => setErr(String((e as Error)?.message ?? e))); };
  useEffect(load, []);
  const hits = useMemo<Hit[]>(() => (lib && q.trim() ? search(lib, q.trim()) : []), [lib, q]);
  const rid = lib ? resolveId(lib, nav.id) : nav.id, contents = nav.id === 'toc', searching = !!q.trim();
  const unit: GuideUnit | null = lib && !contents ? lib.unitOfId.get(rid) ?? null : null;

  // To the section asked for, and mark it.
  useLayoutEffect(() => {
    const m = main.current; if (!m || searching) return;
    setNote('');
    const el = unit && rid !== unit.key ? m.querySelector<HTMLElement>(`[id="${rid}"]`) : null;
    if (!el) { m.scrollTop = 0; return; }
    const row = el.closest<HTMLElement>('tr'), to = row ?? el;
    m.scrollTop = Math.max(0, to.getBoundingClientRect().top - m.getBoundingClientRect().top + m.scrollTop - (row ? m.clientHeight / 3 : 10));
    m.querySelectorAll('.gd-flash').forEach(x => x.classList.remove('gd-flash')); void to.offsetWidth; to.classList.add('gd-flash');
    const t = setTimeout(() => to.classList.remove('gd-flash'), 2600);
    return () => { clearTimeout(t); to.classList.remove('gd-flash'); };
  }, [unit, nav.n, rid, searching, lib]);
  // The pictures of the chapter on screen. Their places are kept free, so nothing moves when they come.
  useEffect(() => {
    if (!lib || !unit || searching) return;
    let on = true;
    art.current?.querySelectorAll<HTMLImageElement>('img[data-pic]').forEach(i => picture(lib, i.dataset.pic!).then(u => { if (on) i.src = u; }, () => { if (on) i.classList.add('gd-nopic'); }));
    return () => { on = false; };
  }, [lib, unit, searching]);
  // The panel takes the keyboard, so Esc closes it, and gives it back.
  useEffect(() => {
    const r = root.current, before = document.activeElement as HTMLElement | null;
    if (place !== 'float' || !r || r.ownerDocument !== document) return;
    if (!r.contains(before)) r.focus({ preventScroll: true });
    return () => { const a = document.activeElement; if ((!a || a === document.body || r.contains(a)) && before?.isConnected && before !== document.body) before.focus({ preventScroll: true }); };
  }, []);

  // Find in the text on screen.
  const paint = () => { const w = root.current?.ownerDocument.defaultView as (Window & { Highlight?: new (...r: Range[]) => unknown; CSS: { highlights?: Paint } }) | null; return w?.Highlight && w.CSS.highlights ? { H: w.Highlight, at: w.CSS.highlights } : null; };
  useEffect(() => {
    const p = paint(); const A = art.current; let all = find && A ? ranges(A, find.trim()) : [];
    if (find && A && !all.length) all = find.trim().split(/\s+/).flatMap(t => ranges(A, t)).sort((x, y) => x.compareBoundaryPoints(0, y)); // the words one by one
    found.current = all; setCount(found.current.length); setCur(0);
    if (p && found.current.length) p.at.set('guide-find', new p.H(...found.current)); else p?.at.delete('guide-find');
    return () => { p?.at.delete('guide-find'); p?.at.delete('guide-find-cur'); };
  }, [find, unit, searching]);
  useEffect(() => {
    const p = paint(), r = found.current[cur], m = main.current; if (!r || !m) { p?.at.delete('guide-find-cur'); return; }
    p?.at.set('guide-find-cur', new p.H(r));
    const b = r.getBoundingClientRect(), v = m.getBoundingClientRect(); if (b.top < v.top + 20 || b.bottom > v.bottom - 20) m.scrollTop += b.top - v.top - m.clientHeight / 3;
  }, [cur, count, find]);
  const step = (d: number) => { if (count) setCur((cur + d + count) % count); };
  const openFind = () => { setFind(find ?? ''); requestAnimationFrame(() => root.current?.querySelector<HTMLInputElement>('.gd-find input')?.select()); };

  const go = (id: string, withFind = '') => { guideGo(id); setFind(withFind || null); guideQuery.value = ''; };
  const onArt = (e: MouseEvent) => {
    const t = e.target as HTMLElement, a = t.closest('a'), s = t.closest<HTMLElement>('[data-show]');
    if (s && lib) { showMe(lib.shows[s.dataset.show!], setNote); return; }
    if (a) { e.preventDefault(); const id = decodeURIComponent((a.getAttribute('href') ?? '').slice(1)); if (id) go(id === 'cover' || id === 'index' ? 'toc' : id); return; }
    t.closest('img')?.classList.toggle('gd-zoom');
  };
  const esc1 = () => { if (find !== null) { setFind(null); main.current?.focus(); } else if (guideQuery.peek()) guideQuery.value = ''; else if (place !== 'popout') closeGuide(); };
  useEffect(() => { guideEsc.f = esc1; return () => { guideEsc.f = null; }; });
  const onKey = (e: KeyboardEvent) => {
    const k = e.key, done = () => { e.preventDefault(); e.stopPropagation(); };
    if (e.ctrlKey && k.toLowerCase() === 'f') { done(); openFind(); return; }
    if (k === 'Escape') { done(); esc1(); return; }
    // Space, arrows and letters are the guide's own here, not the plot's
    if (!e.ctrlKey && !e.altKey && !/^F\d+$/.test(k)) e.stopPropagation();
  };
  const onMouseUp = (e: MouseEvent) => { if (e.button === 3) { e.preventDefault(); guideBack(); } else if (e.button === 4) { e.preventDefault(); guideForward(); } };
  const at = guidePlace.value, where = (p: GuidePlace, n: IconName, name: string) => <button class={`tb ${at === p ? 'on' : ''}`} title={name} aria-label={name} aria-pressed={at === p} onClick={() => setGuidePlace(p)}><Ico n={n} /></button>;
  const hit = (d: number) => (e: KeyboardEvent) => { const n = (e.currentTarget as HTMLElement)[d > 0 ? 'nextElementSibling' : 'previousElementSibling'] as HTMLElement | null; if (n?.classList.contains('gd-hit')) { e.preventDefault(); n.focus(); } };
  return (
    <section class={`guide-root gd-${place}`} ref={root} tabIndex={-1} aria-label="Guide" onKeyDown={onKey} onMouseUp={onMouseUp}>
      <header class="gd-bar">
        <button class="tb" title="Back (Alt+Left)" aria-label="Back" disabled={!canBack.value} onClick={guideBack}>←</button>
        <button class="tb" title="Forward (Alt+Right)" aria-label="Forward" disabled={!canForward.value} onClick={guideForward}>→</button>
        <button class={`gd-btn ${contents && !searching ? 'on' : ''}`} onClick={() => go('toc')}>Contents</button>
        <label class="gd-search"><input class="input" type="search" placeholder="Search the guide" aria-label="Search the guide" value={q} onInput={e => { guideQuery.value = (e.currentTarget as HTMLInputElement).value; }}
          onKeyDown={e => { if (e.key === 'Enter' && hits[0]) { e.preventDefault(); go(hits[0].s.id, q.trim()); } else if (e.key === 'ArrowDown') { e.preventDefault(); root.current?.querySelector<HTMLElement>('.gd-hit')?.focus(); } }} /></label>
        <span class="gd-grow"></span>
        <button class={`gd-btn ${find !== null ? 'on' : ''}`} title="Find in this chapter (Ctrl+F)" aria-pressed={find !== null} onClick={() => (find === null ? openFind() : setFind(null))}>Find</button>
        <span class="gd-places" role="group" aria-label="Where the guide is shown">{where('float', 'edger', 'Panel over the window')}{where('dock', 'edgeb', 'Tab of the bottom panel')}{where('popout', 'popout', 'Own window')}</span>
        <button class="tb" title="Close the guide (Esc)" aria-label="Close the guide" onClick={closeGuide}>×</button>
      </header>
      {find !== null && <div class="gd-find" role="search">
        <input class="input" type="search" placeholder="Find in this chapter" aria-label="Find in this chapter" value={find} onInput={e => setFind((e.currentTarget as HTMLInputElement).value)}
          onKeyDown={e => { if (e.key === 'Enter') { e.preventDefault(); step(e.shiftKey ? -1 : 1); } }} />
        <span class="gd-count" aria-live="polite">{find ? (count ? `${cur + 1} of ${count}` : 'Not found') : ''}</span>
        <button class="tb" title="Previous (Shift+Enter)" aria-label="Previous match" onClick={() => step(-1)}>↑</button>
        <button class="tb" title="Next (Enter)" aria-label="Next match" onClick={() => step(1)}>↓</button>
      </div>}
      {note && <div class="gd-note" role="status">{note}</div>}
      <div class="gd-body">
        <nav class="gd-toc" aria-label="Guide contents">{lib && <Toc lib={lib} unit={unit} go={go} />}</nav>
        <div class="gd-main" ref={main} tabIndex={0}>
          {err && <div class="gd-msg">The guide did not load, {err}. <button class="btn2 sm" onClick={load}>Try again</button></div>}
          {!lib && !err && <div class="gd-msg">Loading the guide.</div>}
          {lib && searching && <div class="gd-hits">
            <div class="gd-hits-h">{hits.length ? `${hits.length}${hits.length >= 40 ? ' or more' : ''} ${hits.length === 1 ? 'section' : 'sections'}` : 'Nothing found.'}</div>
            {hits.map(h => <button key={h.s.id} class="gd-hit" onClick={() => go(h.s.id, q.trim())} onKeyDown={e => { if (e.key === 'ArrowDown') hit(1)(e); else if (e.key === 'ArrowUp') hit(-1)(e); }}>
              <b>{h.s.title}</b><span class="gd-crumb">{h.s.unit.num ? `${h.s.unit.num}  ` : ''}{h.s.unit.title}</span><span class="gd-snip" dangerouslySetInnerHTML={{ __html: mark(h.snippet, q) }} /></button>)}
          </div>}
          {lib && !searching && contents && <Contents lib={lib} go={go} />}
          {lib && !searching && !contents && !unit && <div class="gd-msg">This section is not in the guide. <button class="btn2 sm" onClick={() => go('toc')}>Contents</button></div>}
          {lib && !searching && unit && <article class={`gd-article ${unit.partPage ? 'gd-part' : ''}`} ref={art} data-unit={unit.key} data-target={rid} onClick={onArt} dangerouslySetInnerHTML={{ __html: unit.html }} />}
        </div>
      </div>
    </section>
  );
}

type Go = (id: string) => void;
function Toc({ lib, unit, go }: { lib: GuideLib; unit: GuideUnit | null; go: Go }) {
  return (
    <ul class="gd-tree">
      {lib.units.filter(u => u.front).map(u => <li key={u.key}><button class={`gd-t1 ${unit === u ? 'on' : ''}`} onClick={() => go(u.key)}>{u.title}</button></li>)}
      {lib.parts.map(p => <li key={p.id}><button class={`gd-tph ${unit?.key === p.id ? 'on' : ''}`} onClick={() => go(p.id)}><span class="gd-rn">{p.roman}</span>{p.title}</button>
        <ul>{p.chapters.map(k => { const c = lib.byKey.get(k)!, on = unit === c; return <li key={k}><button class={`gd-t2 ${on ? 'on' : ''}`} onClick={() => go(k)}><span class="gd-cn">{c.num}</span>{c.title}</button>
          {on && c.subs.length > 1 && <ul class="gd-subs">{c.subs.map(s => <li key={s.id}><button onClick={() => go(s.id)}>{s.title}</button></li>)}</ul>}</li>; })}</ul></li>)}
    </ul>
  );
}
function Contents({ lib, go }: { lib: GuideLib; go: Go }) {
  return (
    <div class="gd-contents">
      <h1>PowerAnalyzer guide</h1>
      <p class="gd-lead">The user manual, in the app. Version {lib.version}, {lib.date}. Press <kbd>F1</kbd> with the pointer over anything to open the section that explains it.</p>
      <ul class="gd-front">{lib.units.filter(u => u.front).map(u => <li key={u.key}><button onClick={() => go(u.key)}>{u.title}</button></li>)}</ul>
      {lib.parts.map(p => <section key={p.id}><h2><button onClick={() => go(p.id)}><span class="gd-rn">{p.roman}</span>{p.title}</button></h2><p>{plain(p.blurb)}</p>
        <ul class="gd-chs">{p.chapters.map(k => { const c = lib.byKey.get(k)!; return <li key={k}><button onClick={() => go(k)}><span class="gd-cn">{c.num}</span><span>{c.title}</span>{c.kind && KIND[c.kind] && <i>{KIND[c.kind]}</i>}</button></li>; })}</ul></section>)}
    </div>
  );
}
