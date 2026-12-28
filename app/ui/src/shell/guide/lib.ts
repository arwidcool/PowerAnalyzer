// The loaded guide: finding a section, the search, and what F1 means for an element. No signals and no page parts here
// (tests/guide.test.mjs reads the same data file with it).
export interface GuideSub { id: string; n: string; title: string }
export interface GuideUnit { key: string; title: string; html: string; subs: GuideSub[]; num?: string; short?: string; part?: string; kind?: string; front?: boolean; partPage?: boolean; roman?: string }
export interface GuidePart { id: string; roman: string; title: string; blurb: string; chapters: string[] }
export interface Show { sel: string[]; pane?: 'side' | 'lib' | 'dock'; tab?: string; menu?: string }
export interface Raw {
  version: string; date: string; css: string; parts: GuidePart[]; units: GuideUnit[]; anchors: Record<string, string>;
  rules: [string, string][]; cmd: Record<string, string>; cmdPrefix: [string, string][]; text: Record<string, Record<string, string>>; plot: Record<string, string>;
  shows: Record<string, Show>; pics: Record<string, [number, number, number]>;
}
export interface GuideLib extends Raw { byKey: Map<string, GuideUnit>; unitOfId: Map<string, GuideUnit> }

export function makeLib(raw: Raw): GuideLib {
  const byKey = new Map(raw.units.map(u => [u.key, u])), unitOfId = new Map<string, GuideUnit>();
  for (const u of raw.units) { unitOfId.set(u.key, u); for (const m of u.html.matchAll(/\sid="([^"]+)"/g)) if (!unitOfId.has(m[1])) unitOfId.set(m[1], u); }
  return { ...raw, byKey, unitOfId };
}
/** "chapter#Section" or "chapter#Section|Row" as an id of the text. A row that is not there gives its section. */
export function resolveId(l: GuideLib, id: string): string {
  if (!id.includes('#')) return id;
  const k = id.toLowerCase();
  return l.anchors[k] ?? l.anchors[k.split('|')[0]] ?? id.split('#')[0];
}

/* ---------- search ---------- */
export interface Section { unit: GuideUnit; id: string; title: string; text: string; low: string }
const ENT: Record<string, string> = { amp: '&', lt: '<', gt: '>', nbsp: ' ', quot: '"', middot: '·' };
export const plain = (h: string) => h.replace(/<button[\s\S]*?<\/button>/g, ' ').replace(/<[^>]+>/g, ' ').replace(/&(#\d+|[a-z]+);/gi, (m, e: string) => (e[0] === '#' ? String.fromCodePoint(+e.slice(1)) : ENT[e] ?? m)).replace(/\s+/g, ' ').trim();
const secs = new WeakMap<GuideLib, Section[]>();
export function sections(l: GuideLib): Section[] {
  const have = secs.get(l); if (have) return have;
  const out: Section[] = [];
  for (const u of l.units) {
    const parts = u.html.split(/(<h3 id="[^"]+">)/);
    const add = (id: string, title: string, html: string) => { const text = plain(html); out.push({ unit: u, id, title, text, low: `${title} ${text}`.toLowerCase() }); };
    add(u.key, u.title, parts[0].replace(/<nav[\s\S]*?<\/nav>|<h[12][^>]*>[\s\S]*?<\/h[12]>|<div class="m-(?:eyebrow|num)">[\s\S]*?<\/div>/g, ' '));
    for (let i = 1; i < parts.length; i += 2) {
      const id = /id="([^"]+)"/.exec(parts[i])![1], sub = u.subs.find(s => s.id === id), body = parts[i + 1] ?? '';
      add(id, sub ? sub.title : id, body.replace(/^[\s\S]*?<\/h3>/, ''));
    }
  }
  secs.set(l, out); return out;
}
export interface Hit { s: Section; score: number; snippet: string }
export function search(l: GuideLib, q: string, max = 40): Hit[] {
  const terms = q.toLowerCase().split(/\s+/).filter(Boolean), out: Hit[] = [];
  if (!terms.length) return out;
  for (const s of sections(l)) {
    if (!terms.every(t => s.low.includes(t))) continue;
    const title = s.title.toLowerCase(); let score = (s.unit.partPage ? -10 : 0) + (terms.length > 1 && title.includes(terms.join(' ')) ? 90 : 0);
    for (const t of terms) {
      if (title.includes(t)) score += title === t ? 60 : 25;
      let n = 0, at = -1; while (n < 6 && (at = s.low.indexOf(t, at + 1)) >= 0) n++;
      score += n;
    }
    const i = s.text.toLowerCase().indexOf(terms[0]), a = Math.max(0, i - 50);
    out.push({ s, score, snippet: `${a > 0 ? '…' : ''}${s.text.slice(a, a + 150)}${a + 150 < s.text.length ? '…' : ''}` });
  }
  return out.sort((a, b) => b.score - a.score).slice(0, max);
}

/* ---------- F1 ---------- */
/** An element as F1 needs it. The page gives real ones. */
export interface El { matches(s: string): boolean; closest(s: string): El | null; getAttribute(n: string): string | null; textContent: string | null; parentElement: El | null; querySelector(s: string): El | null; ownerDocument?: unknown }
export const words = (e: El | null) => (e?.textContent ?? '').replace(/\s+/g, ' ').trim();
const norm = (s: string) => s.toLowerCase().replace(/[.…:]+$/, '').replace(/\s+/g, ' ').trim();
/** The longest entry the words begin with. */
const begins = (t: string, table: Record<string, string>) => { const k = Object.keys(table).sort((a, b) => b.length - a.length).find(k => t.startsWith(k)); return k === undefined ? null : table[k]; };
export function cmdHelp(l: GuideLib, id: string): string | null { return l.cmd[id] ?? l.cmdPrefix.find(([p]) => id.startsWith(p))?.[1] ?? null; }

/** A rule's target. "@cmd": the command of the row. "@text:T": the element's own words in table T. "@attr:A:T": an
 *  attribute's. "@at:T:SEL": the words of SEL in the element. "@page:T:SEL": of SEL in the document. */
function target(l: GuideLib, to: string, n: El): string | null {
  if (to[0] !== '@') return to;
  const [kind, a, ...rest] = to.slice(1).split(':'), sel = rest.join(':');
  if (kind === 'cmd') { const id = n.getAttribute('data-cmd'); return id ? cmdHelp(l, id) : null; }
  if (kind === 'text') return begins(words(n), l.text[a]);
  if (kind === 'attr') return begins(n.getAttribute(a) ?? '', l.text[sel]);
  if (kind === 'at') return begins(words(n.querySelector(sel)), l.text[a]);
  if (kind === 'page') return begins(words((n.ownerDocument as El | undefined)?.querySelector(sel) ?? null), l.text[a]);
  return null;
}
/** What to call a control: its own words, its name, its hint, then the words of the row it is in. */
function* names(el: El, stop: El): Generator<string> {
  for (let n: El | null = el; n; n = n.parentElement) {
    for (const a of ['aria-label', 'title']) { const t = n.getAttribute(a); if (!t) continue; const w = t.replace(/\s\([^)]*\)$/, ''); yield w; if (w.includes(':')) yield w.split(':')[0]; if (w.endsWith(' in own window')) yield 'in own window'; }
    const t = words(n); if (t && t.length < 60) yield t;
    const first = n.querySelector('span, b, th, td, h4, small'); if (first) { const f = words(first); if (f && f.length < 60) yield f; }
    if (n === stop) return;
  }
}
/** The section, and where it has a table row for this very control, the row. */
export function helpFor(l: GuideLib, el: El): { to: string; rule: string } | null {
  for (let n: El | null = el; n; n = n.parentElement) for (const [sel, to] of l.rules) {
    let hit = false;
    try { hit = n.matches(sel); } catch { /* a selector this browser does not know */ }
    const t = hit ? target(l, to, n) : null;
    if (!t) continue;
    if (t.includes('#') && !t.includes('|')) {
      const base = t.toLowerCase();
      for (const w of names(el, n)) { const k = `${base}|${norm(w)}`; if (l.anchors[k]) return { to: k, rule: sel }; }
    }
    return { to: t, rule: sel };
  }
  return null;
}
