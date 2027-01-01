#!/usr/bin/env node
// The user manual: content/*.md -> out/manual.html (one file, pictures inside) and out/PowerAnalyzer-User-Manual.pdf, and the
// in-app guide ui/src/assets/guide (guide.mjs). One Chrome render holds everything, so the PDF keeps its tags and bookmarks.
// Page numbers of the contents, the links and the index come from a first render.
//   node manual/build.mjs                 all of it
//   node manual/build.mjs guide           only the in-app guide, no Chrome
//   node manual/build.mjs check           is the in-app guide what the sources make now
//   node manual/build.mjs hardware        the hardware manual of the full instrument (books.mjs, content-hw)
//   node manual/build.mjs standalone      the hardware manual of the standalone
//   node manual/build.mjs programming     the programming manual (scpidoc.mjs, content-prog)
// Env: PA_PUPPETEER = a folder whose node_modules has puppeteer-core. CHROME = the browser. PA_MANUAL_OUT = another output folder.
import { createRequire } from 'node:module';
import { writeFileSync, mkdirSync, readFileSync, existsSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { pathToFileURL } from 'node:url';
import path from 'node:path';
import { here, root, imgDir, esc, strip, resetFigures, chaptersOf, voice, VERSION, DATE, tidy } from './lib.mjs';
import { USER, BOOKS } from './books.mjs';
import { emitGuide } from './guide.mjs';

const what = process.argv[2] ?? 'all', book = BOOKS[what] ?? USER, { PARTS, FRONT, SEE, gen, GLOSSARY } = book;
const out = process.env.PA_MANUAL_OUT || path.join(here, 'out');
const byFile = chaptersOf(gen, book.dir, book.pre);
const take = key => { const c = byFile.get(key); if (!c) throw new Error(`structure.mjs names the chapter "${key}", no content file has it`); return c; };
{ const used = new Set([...FRONT, ...PARTS.flatMap(p => p.chapters)]); for (const k of byFile.keys()) if (!used.has(k)) throw new Error(`chapter "${k}" is in no part of structure.mjs`); }
const KIND = { tutorial: 'Tutorial', howto: 'How-to', explanation: 'Explanation', reference: 'Reference', lookup: 'Look-up' };
// headings that mean little alone in an index: listed under their chapter
const GENERIC = new Set(['the panel', 'the table', 'the controls', 'limits', 'install', 'messages', 'files', 'examples', 'settings', 'the pages', 'what it shows', 'tools', 'output', 'display', 'run', 'where next', 'before you start', 'record', 'mode', 'colours', 'view', 'network', 'storage', 'system', 'sampling', 'measurement', 'protection', 'front panel']);

function assemble(pages, guide = false) {
  const PG = id => (guide ? '' : pages ? pages[id] ?? '' : '000'), pg = id => (guide ? '' : `<span class="pg">${PG(id)}</span>`);
  const chapters = []; let n = 0;
  for (const part of PARTS) for (const key of part.chapters) chapters.push({ ...take(key), part, num: String(++n).padStart(2, '0') });
  const fronts = FRONT.map(key => ({ ...take(key), front: true, num: '' }));
  const by = Object.fromEntries([...chapters, ...fronts].map(c => [c.key, c]));
  const ids = new Set(['toc', 'index', 'cover', 'refdiv']), index = []; let termN = 0;
  for (const c of [...fronts, ...chapters]) {
    resetFigures(c.num); c.subs = [];
    c.html = c.body().replace(/<h3>([\s\S]*?)<\/h3>/g, (_, t) => {
      const id = `s${c.num || c.key}-${c.subs.length + 1}`, label = c.num ? `${c.num}.${c.subs.length + 1}` : '', plain = strip(t.replace(/\{\{term:([^}]*)\}\}/g, '$1'));
      if (c.subs.some(s => s.plain.toLowerCase() === plain.toLowerCase())) throw new Error(`two sections of "${c.key}" are called "${plain}"`);
      c.subs.push({ id, n: label, title: t, plain }); ids.add(id);
      if (!c.front) index.push(GENERIC.has(plain.toLowerCase()) || c.indexSub ? { main: c.short, sub: plain, id } : { main: plain, id, ctx: c.short });
      return `<h3 id="${id}">${label ? `<span class="hn">${label}</span>` : ''}${t}</h3>`;
    }).replace(/\{\{term:([^}]*)\}\}/g, (_, t) => { const id = `t${++termN}`; ids.add(id); index.push({ main: strip(t), id }); return `<span id="${id}">${t}</span>`; })
      .replace(/<code class="anchor" data-id="([^"]+)" data-ix="([^"]*)">/g, (_, id, ix) => { ids.add(id); if (ix) index.push({ main: ix, id }); return `<code id="${id}">`; });
    // a table row that begins with a bold name can be opened by itself: F1 on a control goes to its row
    c.rows = {};
    if (guide) { let sub = null, n = 0; c.html = c.html.replace(/<h3 id="([^"]+)">|<tr><td><b>([^<]*)<\/b>/g, (m, h, name) => { if (h) { sub = c.subs.find(s => s.id === h); n = 0; return m; } if (!sub) return m; const key = `${c.key}#${sub.plain}|${strip(name)}`.toLowerCase(); if (key in c.rows) return m; const id = `${sub.id}r${++n}`; c.rows[key] = id; return `<tr><td id="${id}"><b>${name}</b>`; }); }
    ids.add(c.front ? c.key : 's' + c.num);
  }
  for (const p of PARTS) ids.add(p.id);
  const find = key => {
    const [ck, sub] = key.split('#'), c = by[ck]; if (!c) throw new Error(`link to an unknown chapter: ${key}`);
    if (!sub) return { id: c.front ? c.key : 's' + c.num, text: c.title };
    const s = c.subs.find(x => x.plain.toLowerCase() === sub.toLowerCase()); if (!s) throw new Error(`link to an unknown section: ${key}`);
    return { id: s.id, text: s.plain };
  };
  const refs = s => s.replace(/\{\{ref:([^|}]+)(?:\|([^}]*))?\}\}/g, (_, key, label) => { const r = find(key); return `<a class="xref" href="#${r.id}">${label || r.text}</a>${guide ? '' : `<span class="xp">, p.&nbsp;${PG(r.id)}</span>`}`; });
  for (const [from, to, key] of SEE) index.push({ main: from, see: to, id: find(key).id });
  for (const c of chapters) for (const t of c.tasks) for (const s of t.syn) index.push({ main: s, see: t.title, id: find(`${c.key}#${t.title}`).id });
  for (const g of GLOSSARY) index.push({ main: g.term, id: find(g.ref).id });

  const units = [], sections = []; let pageCss = '';
  const head = (name, t) => { pageCss += `@page ${name} { @top-right { content:"${strip(t).replace(/["\\]/g, '')}"; font:600 7.4pt/1 Barlow; letter-spacing:.12em; text-transform:uppercase; color:var(--muted); vertical-align:bottom; margin-bottom:2.4mm; padding-bottom:2.2mm; border-bottom:.5pt solid var(--rule); } }\n`; };
  sections.push(`<div class="cover" id="cover"><div class="covmark"><div class="covname">Power<b>Analyzer</b></div></div>
  <div class="covtext"><div class="covtag">${book.tag}</div><div class="covshot"${book.coverStyle ?? ''}><img src="img/${book.cover[0]}.png" alt="${book.cover[1]}"></div></div>
  <div class="covfoot"><div>${book.name}</div><div>Version ${VERSION} &nbsp;&middot;&nbsp; ${DATE}</div><div>${book.foot}</div></div></div>`);
  for (const f of fronts) { head(`fr-${f.key}`, f.title); const h = `<h1 class="h2">${f.title}</h1>${f.html}`; sections.push(`<section class="brk front" id="${f.key}" style="page:fr-${f.key}">${h}</section>`); units.push({ key: f.key, front: true, title: f.title, subs: f.subs, rows: f.rows, html: `<section class="front" id="${f.key}">${h}</section>` }); }
  head('fr-toc', 'Contents');
  let ref = false;
  sections.push(`<section class="brk front" id="toc" style="page:fr-toc"><h1 class="h2">Contents</h1><p class="small dim" style="margin:3mm 0 2mm">Every chapter opens with its own list of sections. The PDF bookmarks hold the full tree.</p><div class="toc">${fronts.map(f => `<a class="t2" href="#${f.key}"><span class="tn"></span><span>${f.title}</span>${pg(f.key)}</a>`).join('')}${PARTS.map(p => {
    const div = p.reference && !ref ? (ref = true, `<div class="tpart ref"><span class="tn"></span><a href="#refdiv">Reference</a>${pg('refdiv')}</div>`) : '';
    return div + `<div class="tpart"><span class="tn">${p.roman}</span><a href="#${p.id}">${p.title}</a>${pg(p.id)}</div>` + chapters.filter(c => c.part === p).map(c => `<a class="t2" href="#s${c.num}"><span class="tn">${c.num}</span><span>${c.title}<span class="kind">${KIND[c.kind] ?? ''}</span></span>${pg('s' + c.num)}</a>`).join('');
  }).join('')}<div class="tpart"><span class="tn"></span><a href="#index">Index</a>${pg('index')}</div></div></section>`);
  ref = false;
  for (const p of PARTS) {
    const pc = chapters.filter(c => c.part === p);
    if (p.reference && !ref) { ref = true; sections.push(`<div class="partpage refdiv" id="refdiv"><div class="pnum">Reference</div><h1 class="part">Every window, panel, setting and command</h1><div class="rule"></div><p>From here on the manual describes PowerAnalyzer as it is, one window or panel at a time. Look things up here. To learn it, go back to Part I. To get a job done, use Part II. When something is wrong, use Part III.</p><div class="plist">${PARTS.filter(x => x.reference).map(x => `<a href="#${x.id}"><span class="tn">${x.roman}</span><span>${x.title}</span>${pg(x.id)}</a>`).join('')}</div></div>`); }
    const ph = `<div class="partpage" id="${p.id}"><div class="pnum"><span>Part</span>${p.roman}</div><h1 class="part">${p.title}</h1><div class="rule"></div><p>${p.blurb}</p><div class="plist">${pc.map(c => `<a href="#s${c.num}"><span class="tn">${c.num}</span><span>${c.title}</span>${pg('s' + c.num)}</a>`).join('')}</div></div>`;
    sections.push(ph); units.push({ key: p.id, partPage: true, title: p.title, roman: p.roman, subs: [], rows: {}, html: ph });
    for (const c of pc) {
      head(`ch${c.num}`, `${p.roman}  ${p.title}  ›  ${c.num}  ${c.short}`);
      const mini = c.subs.length > 1 ? `<nav class="minitoc">${c.subs.map(s => `<a href="#${s.id}"><span class="hn">${s.n}</span><span>${strip(s.plain).replace(/</g, '&lt;')}</span>${pg(s.id)}</a>`).join('')}</nav>` : '';
      const h = `<section class="brk${c.kind === 'tutorial' ? ' tut' : ''}" id="s${c.num}" style="page:ch${c.num}"><header class="opener"><div class="eyebrow"><span><b>Part ${p.roman}</b> &nbsp;${p.title}</span><span class="kind">${KIND[c.kind]}</span><a class="back" href="#toc">Contents</a><a href="#index">Index</a></div><div class="num">${c.num}</div><h2>${c.title}</h2>${mini}</header>${c.html}</section>`;
      sections.push(h); units.push({ key: c.key, num: c.num, title: c.title, short: c.short, part: p.id, kind: c.kind, subs: c.subs.map(s => ({ id: s.id, n: s.n, title: s.plain })), rows: c.rows, html: h });
    }
  }
  // tables get a name for a screen reader: the heading above them
  const finish = src => { let last = ''; return refs(src).replace(/<h[1-4][^>]*>([\s\S]*?)<\/h[1-4]>|<table class="([^"]*)">/g, (all, h, cls) => { if (h !== undefined) { last = strip(h).replace(/^\d+\.\d+\s*/, ''); return all; } return `<table class="${cls}"><caption class="sr">${esc(last || 'Table')}</caption>`; }); };
  if (guide) return { units: units.map(u => ({ ...u, html: finish(u.html) })), chapters, ids };

  // the index
  const norm = s => strip(s).replace(/^[.(\-_*"]+/, '').toLowerCase(), groups = new Map();
  for (const e of index) { const key = norm(e.main); if (!key) continue; if (!groups.has(key)) groups.set(key, { main: e.main, key, locs: [], subs: new Map(), see: [] }); const g = groups.get(key); if (e.see) { if (norm(e.see) !== key) g.see.push(e); else g.locs.push(e); } else if (e.sub) g.subs.set(e.sub, [...g.subs.get(e.sub) ?? [], e.id]); else g.locs.push(e); }
  for (const g of groups.values()) if (new Set(g.locs.filter(l => l.ctx).map(l => l.ctx)).size > 1) { for (const l of g.locs.filter(l => l.ctx)) g.subs.set(l.ctx, [...g.subs.get(l.ctx) ?? [], l.id]); g.locs = g.locs.filter(l => !l.ctx); }
  const locs = l => { const seen = new Set(); return l.filter(id => { const p = PG(id); if (seen.has(p) && pages) return false; seen.add(p); return true; }).map(id => `<a href="#${id}">${PG(id)}</a>`).join(', '); };
  let letter = '';
  const ix = [...groups.values()].sort((a, b) => a.key.localeCompare(b.key, 'en', { numeric: true })).map(g => {
    const l = /[a-z]/.test(g.key[0]) ? g.key[0].toUpperCase() : '#', hl = l !== letter ? `<div class="il">${(letter = l) === '#' ? 'Symbols and numbers' : l}</div>` : '', own = locs(g.locs.map(x => x.id));
    const see = [...new Map(g.see.map(s => [s.see, s])).values()].map(s => `<span class="seex">see</span> ${esc(strip(s.see))} <span class="pgs"><a href="#${s.id}">${PG(s.id)}</a></span>`).join('. ');
    return `${hl}<div class="e">${esc(strip(g.main))}${own ? ` <span class="pgs">${own}</span>` : ''}${see ? (own ? '. ' : ' ') + see : ''}</div>` + [...g.subs].sort((a, b) => a[0].localeCompare(b[0])).map(([s, x]) => `<div class="e sub">${esc(s)} <span class="pgs">${locs(x)}</span></div>`).join('');
  }).join('');
  head('ix', 'Index');
  sections.push(`<section class="brk" id="index" style="page:ix"><header class="opener"><div class="eyebrow"><span><b>Index</b></span><a class="back" href="#toc">Contents</a></div><div class="num">A–Z</div><h2>Index</h2></header><p class="small dim">${book.indexNote} <i>see</i> sends you to the word this manual uses.</p><div class="idx">${ix}</div></section>`);
  const fonts = [400, 500, 600, 700, 800].map(w => `@font-face{font-family:Barlow;font-weight:${w};src:url(data:font/woff2;base64,${b64(`barlow-latin-${w}-normal`)}) format('woff2')}`).join('') + `@font-face{font-family:'JetBrains Mono';font-weight:400;src:url(data:font/woff2;base64,${b64('jetbrains-mono-latin-400-normal')}) format('woff2')}`;
  const css = readFileSync(path.join(here, 'print.css'), 'utf8').replace('/*FONTS*/', fonts).replace('${VERSION}', VERSION).replace('${DATE}', DATE).replace(USER.head, book.head) + (book.css ?? '') + pageCss;
  const html = `<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>${book.title}</title><style>${css}</style></head><body>${tidy(finish(sections.join('\n')).replace(/\{\{show:[^}]*\}\}/g, ''))}</body></html>`;
  return { html, ids: [...ids], chapters, groups: groups.size };
}
const b64 = f => readFileSync(path.join(root, 'ui/src/assets/fonts', f + '.woff2')).toString('base64');

// ---------------------------------------------------------------- text rules, then the guide
{
  const bad = []; let n = 0;
  for (const c of byFile.values()) { resetFigures(1); const h = c.body(); n++; for (const v of voice(`${c.title}. ${h}`)) bad.push(`${c.file}, ${c.key}: ${v}`); }
  if (bad.length) { console.error(`manual: ${bad.length} text rule hits\n  ${bad.join('\n  ')}`); process.exit(1); }
  console.log(`manual: ${n} chapters, text rules clean`);
}
// the in-app guide belongs to the user manual alone
const r = book.guide && emitGuide(assemble(null, true), { PARTS, VERSION, DATE }, { check: what === 'check' });
if (what === 'check') { console.log(r.fresh ? 'guide: up to date' : 'guide: OUT OF DATE, run node manual/build.mjs guide'); process.exit(r.fresh ? 0 : 1); }
if (what === 'guide') process.exit(0);

// ---------------------------------------------------------------- render
mkdirSync(out, { recursive: true });
const req = createRequire(path.join(process.env.PA_PUPPETEER || root, 'package.json')), puppeteer = req('puppeteer-core');
const py = (script, ...args) => execFileSync('python', ['-c', script, ...args], { encoding: 'utf8', windowsHide: true, maxBuffer: 1 << 28 });
const PAGES = `
import pypdf, sys, json, warnings
warnings.filterwarnings("ignore")
r = pypdf.PdfReader(sys.argv[1]); o = {}
for n, d in r.named_destinations.items():
    try: o[n.lstrip('/')] = r.get_destination_page_number(d) + 1
    except Exception: pass
print(json.dumps({"pages": len(r.pages), "dests": o}))`;
const browser = await puppeteer.launch({ executablePath: process.env.CHROME ?? 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: true, protocolTimeout: 600000 });
let info = { dests: null, pages: 0 }, a;
const inlineImgs = h => h.replace(/(src|href)="img\/([\w-]+)\.png"/g, (_, a, f) => `${a}="data:image/png;base64,${readFileSync(path.join(imgDir, f + '.png')).toString('base64')}"`);
try {
  for (let pass = 1; pass <= 4; pass++) {
    const was = info.dests; a = assemble(was);
    writeFileSync(path.join(out, 'manual.html'), inlineImgs(a.html));
    const page = await browser.newPage();
    await page.goto(pathToFileURL(path.join(out, 'manual.html')).href, { waitUntil: 'load', timeout: 120000 });
    await page.evaluate(() => document.fonts.ready);
    await page.pdf({ path: path.join(out, 'pass.pdf'), printBackground: true, preferCSSPageSize: true, outline: true, tagged: true, timeout: 600000 });
    await page.close();
    info = JSON.parse(py(PAGES, path.join(out, 'pass.pdf')));
    const moved = was ? Object.keys(info.dests).filter(x => info.dests[x] !== was[x]).length : -1;
    console.log(`pass ${pass}: ${info.pages} pages${was ? `, ${moved} moved` : ''}`);
    if (moved === 0) break;
  }
} finally { await browser.close(); }
const linked = new Set([...a.html.matchAll(/href="#([^"]+)"/g)].map(m => m[1])), miss = [...linked].filter(id => !a.ids.includes(id) || !(id in info.dests));
if (miss.length) { console.error(`${miss.length} links lead nowhere: ${miss.slice(0, 8).join(', ')}`); process.exit(1); }
const starts = a.chapters.map(c => info.dests['s' + c.num]);
const tabs = PARTS.map((p, j) => { const cs = a.chapters.filter(c => c.part === p), i1 = a.chapters.indexOf(cs.at(-1)), from = info.dests['s' + cs[0].num], next = [starts[i1 + 1], info.dests[PARTS[j + 1]?.id], info.dests.refdiv, info.dests.index].filter(x => x > from); return { k: j, label: `${p.roman}  ${(p.tab ?? p.title).toUpperCase()}`, from, to: Math.min(...next) - 1 }; });
const pdf = path.join(out, book.file);
console.log(py(`
import sys, json, pymupdf, pypdf, warnings
warnings.filterwarnings("ignore")
d = pymupdf.open(sys.argv[1]); m = d.metadata
# something wider than the page makes Chrome shrink every page: the dark cover then no longer reaches the edge
if max([x["rect"].x1 for x in d[0].get_drawings() if x["rect"].height > 400] or [0]) < d[0].rect.width - 2: sys.exit("a page is too wide: something runs over its column")
m.update({"title": "${book.title}", "author": "PowerAnalyzer", "subject": "${book.name}, version ${VERSION}", "keywords": "PowerAnalyzer, bench supply, current analyzer, ${book.name.toLowerCase()}"})
d.set_metadata(m); d.set_pagemode("UseOutlines"); MM = 72 / 25.4
for t in json.loads(sys.argv[3]):
    top = (22 + t["k"] * 27) * MM; h = 25 * MM; w = 6.5 * MM
    for pno in range(t["from"] - 1, min(t["to"], d.page_count)):
        pg = d[pno]; W = pg.rect.width
        pg.draw_rect(pymupdf.Rect(W - w, top, W, top + h), color=None, fill=(1, 0.42, 0), overlay=True)
        tw = pymupdf.get_text_length(t["label"], fontname="hebo", fontsize=5.6)
        pg.insert_text(pymupdf.Point(W - w / 2 - 2.1, top + h / 2 - tw / 2), t["label"], fontname="hebo", fontsize=5.6, rotate=270, color=(0.05, 0.05, 0.05))
d.save(sys.argv[2], garbage=1, deflate=True, use_objstms=1); d.close()
r = pypdf.PdfReader(sys.argv[2]); names = set(k.lstrip('/') for k in r.named_destinations); links = bad = 0
for p in r.pages:
    for a in p.get("/Annots") or []:
        a = a.get_object()
        if a.get("/Subtype") != "/Link": continue
        dd = a.get("/Dest") or ((a.get("/A") or {}).get("/D") if (a.get("/A") or {}).get("/S") == "/GoTo" else None)
        if dd is None: continue
        links += 1
        if isinstance(dd, str) and str(dd).lstrip('/') not in names: bad += 1
print(len(r.pages), "pages,", links, "internal links,", bad, "broken,", len(r.outline), "bookmarks at the top, tagged", "/StructTreeRoot" in r.trailer["/Root"])
sys.exit(1 if bad else 0)
`, path.join(out, 'pass.pdf'), pdf, JSON.stringify(tabs)).trim());
console.log(`${a.chapters.length} chapters, ${a.chapters.reduce((s, c) => s + c.subs.length, 0)} sections, ${a.groups} index entries -> ${pdf}`);
void existsSync;
