// The manual's own small Markdown, turned into the HTML both outputs share (print.css and guide.css style it).
//
// A content file holds chapters. Each starts with a line "@@ key | Title | short | kind".
//   ### Title             a section with its own number and link
//   > text                the lead
//   1. text               a step.  "  => text" under it: You should see.  "  !! what | fix": If you see
//   - text                a bullet
//   | a | b |             a table, the first row is its head.  "{cls}" on the line before: its class
//   !note Title. | text   also !tip, !caution, !warning
//   ![name](caption)      a picture of manual/img, .png or .svg (drawn into the page, so its lines and text stay sharp).  "{w=120}" at the end: printed width in mm, "{pdf}" or "{w=120 pdf}": not in the guide
//   %goal %before %result %see %syn   lines of a task.  "%ifnot" before a table: If it does not work
//   %show id              the app's Show me button (guide only)
//   %gen name             a part made from the code (gen.mjs)
// In a line: **on screen**, `typed`, [[Ctrl+S]], {File > Export...}, *"message"*, <<key#section::label>>, ^^term^^
import { readFileSync, readdirSync, existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

export const here = path.dirname(fileURLToPath(import.meta.url));
export const root = path.resolve(here, '..');
export const imgDir = path.join(here, 'img');
export const VERSION = JSON.parse(readFileSync(path.join(root, 'ui/package.json'), 'utf8')).version;
export const DATE = '1 January 2027';

export const esc = s => String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
export const attr = s => esc(s).replace(/"/g, '&quot;');
export const strip = s => String(s).replace(/<[^>]+>/g, '').replace(/&nbsp;/g, ' ').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&amp;/g, '&').replace(/\s+/g, ' ').trim();

const GESTURE = /click|drag|wheel|pinch|scroll|hover|tap|finger|press$/i;
export const act = s => `<span class="act">${esc(s)}</span>`;
export const k = s => String(s).split(' / ').map(x => {
  if (GESTURE.test(x)) return act(x);
  const p = x === '+' ? ['+'] : x.split(/\+(?=.)/);
  return `<span class="chord">${p.map(q => `<kbd>${esc(q)}</kbd>`).join('<span class="plus">+</span>')}</span>`;
}).join(' or ');
export const menu = s => `<span class="menu">${s.split(' > ').map(x => `<b>${esc(x)}</b>`).join('<span class="sep">›</span>')}</span>`;

/** One line of text. Code and links are cut out first, so nothing inside them is read as markup. */
export function inline(s) {
  const kept = [], keep = h => `\u0001${kept.push(h) - 1}\u0002`;
  let t = String(s)
    .replace(/`([^`]+)`/g, (_, c) => keep(`<code>${esc(c)}</code>`))
    .replace(/<<([^>:]+?)(?:::([^>]+))?>>/g, (_, key, l) => keep(`{{ref:${key}${l ? '|' + esc(l) : ''}}}`))
    .replace(/\[\[(.+?)\]\]/g, (_, x) => keep(k(x)))
    .replace(/\{([A-Z][^{}]* > [^{}]*)\}/g, (_, x) => keep(menu(x)));
  t = esc(t)
    .replace(/\^\^(.+?)\^\^/g, (_, x) => `{{term:${x}}}`)
    .replace(/\*\*(.+?)\*\*/g, '<b>$1</b>')
    .replace(/\*&quot;(.+?)&quot;\*|\*"(.+?)"\*/g, (_, a, b) => `<i>"${a ?? b}"</i>`);
  while (/\u0001/.test(t)) t = t.replace(/\u0001(\d+)\u0002/g, (_, n) => kept[+n]);
  t = t.replace(/(\.\.\.<\/b><\/span>)\.(?= |$)/g, '$1');   // a menu row that ends in dots needs no full stop
  return t;
}

/** A figure stays with its unit, and a short word with a hyphen in one piece. For the printed books. */
const UNIT = /(\d) (?=(?:[nµmkMG]?(?:V|A|W|Ω|F|Hz|s|m|J|C|Wh|Ah|B|baud|bit)|[µm]?V peak|%|°C|min|mm|mm²|h|AWG|bit\/s|Mbit\/s|Gbit\/s)(?![\wµ]))/g;
export const tidy = html => html.split(/(<svg[\s\S]*?<\/svg>|<style>[\s\S]*?<\/style>|<pre[\s\S]*?<\/pre>|<code>[\s\S]*?<\/code>|<title>[\s\S]*?<\/title>|<[^>]+>)/).map((x, i) => i % 2 ? x
  : x.replace(UNIT, '$1&nbsp;').replace(/\b0 to 15(?=&nbsp;V)/g, '0&nbsp;to&nbsp;15').replace(/\band \?/g, 'and&nbsp;?').replace(/(?<![\w-])(?:\d+-bit|Pre-regulator|pre-regulator|[Oo]ver-(?:voltage|current)|USB-[ABC]|[Ss]elf-test|[a-z]{4,7}-(?:up|on|off))(?![\w-])/g, '<span style="white-space:nowrap">$&</span>')).join('');

export const tbl = (head, rows, cls = '') => `<table class="${[cls, rows.length <= 6 ? 'keep' : ''].filter(Boolean).join(' ')}"><thead><tr>${head.map(h => `<th scope="col">${h}</th>`).join('')}</tr></thead><tbody>${rows.map(r => `<tr>${r.map(c => `<td>${c ?? ''}</td>`).join('')}</tr>`).join('')}</tbody></table>`;

let figN = 0, chapNum = '';
export const resetFigures = n => { figN = 0; chapNum = String(n).replace(/^0/, ''); };
export const meta = existsSync(path.join(imgDir, 'meta.json')) ? JSON.parse(readFileSync(path.join(imgDir, 'meta.json'), 'utf8')) : {};
/** A picture's size: from the capture, else from the file (renders and drawings are not captured). */
export function sizeOf(name) {
  if (meta[name]) return meta[name];
  const file = path.join(imgDir, name + '.png'), vec = path.join(imgDir, name + '.svg');
  if (!existsSync(file) && existsSync(vec)) { const s = readFileSync(vec, 'utf8').replace(/\r/g, ''), [, w, h] = /viewBox="0 0 ([\d.]+) ([\d.]+)"/.exec(s); return { w: +w, h: +h, vec: s }; }
  if (!existsSync(file)) return null;
  const head = readFileSync(file); return { w: head.readUInt32BE(16), h: head.readUInt32BE(20) };
}
/** A picture. Printed at 0.2 mm a screen pixel up to the page, so its text stays readable. */
/** `pdf`: a large render or a drawing of a set-up, printed only: the guide on the unit's card leaves it out. */
export function fig(name, caption, w, pdf) {
  const m = sizeOf(name), label = `Figure ${chapNum ? chapNum + '.' : ''}${++figN}`;
  if (m?.vec) return `<figure class="vec"${pdf ? ' data-pdf' : ''} style="max-width:${Math.min(174, w ?? m.w)}mm">${m.vec.replace('<svg ', `<svg role="img" aria-label="${attr(strip(inline(caption)).slice(0, 155))}" `)}<figcaption><span class="fn">${label}</span><span>${inline(caption)}</span></figcaption></figure>`;
  if (!m || !existsSync(path.join(imgDir, name + '.png'))) throw new Error(`no picture "${name}": run manual/capture.mjs`);
  const mm = Math.min(174, w ?? Math.max(56, Math.round(m.w * 0.2)));
  return `<figure${pdf ? ' data-pdf' : ''} style="max-width:${mm}mm"><img src="img/${name}.png" width="${m.w}" height="${m.h}" alt="${attr(strip(inline(caption)).slice(0, 155))}"><figcaption><span class="fn">${label}</span><span>${inline(caption)}</span></figcaption></figure>`;
}

const cells = l => l.trim().replace(/^\||\|$/g, '').split(/(?<!\\)\|/).map(c => inline(c.trim().replace(/\\\|/g, '|')));

/** The chapters of one file. `gen`: the parts made from the code. */
export function parse(text, gen = {}) {
  const out = [];
  for (const block of text.replace(/\r/g, '').split(/^@@ /m).slice(1)) {
    const nl = block.indexOf('\n'), [key, title, short, kind] = block.slice(0, nl).split('|').map(s => s.trim());
    const src = block.slice(nl + 1), tasks = [];
    out.push({ key, title, short: short || title, kind, tasks: tasksOf(src), body: () => body(src, gen, tasks) });
  }
  return out;
}
/** Titles and other words of the tasks in a chapter, for the task index. */
const tasksOf = src => [...src.matchAll(/^### (.+)\n(?:%show .+\n)?%syn (.+)$/gm)].map(m => ({ title: m[1].trim(), syn: m[2].split(',').map(s => s.trim()) }));

function body(src, gen) {
  const L = src.split('\n'), h = [];
  let i = 0, task = false;
  const endTask = () => { if (task) { h.push('</div>'); task = false; } };
  const para = (cls, lab, t) => h.push(`<p class="${cls}">${lab ? `<span class="lbl">${lab}</span>` : ''}${inline(t)}</p>`);
  const table = (cls = '') => { const rows = []; while (i < L.length && L[i].startsWith('|')) { if (!/^[|\s:-]+$/.test(L[i]) || !rows.length) rows.push(cells(L[i])); i++; } const n = rows[0].length; for (const r of rows) if (r.length !== n) throw new Error(`table row with ${r.length} of ${n} cells: ${strip(r.join(' | ')).slice(0, 120)}`); return tbl(rows[0], rows.slice(1), cls); };
  while (i < L.length) {
    const l = L[i];
    if (!l.trim()) { i++; continue; }
    if (l.startsWith('### ')) {
      endTask();
      if (/^%(syn|goal)/.test(L[i + 1] ?? '') || /^%(syn|goal)/.test(L[i + 2] ?? '')) { h.push('<div class="task">'); task = true; }
      h.push(`<h3>${inline(l.slice(4).trim())}</h3>`); i++; continue;
    }
    if (l.startsWith('#### ')) { h.push(`<h4>${inline(l.slice(5))}</h4>`); i++; continue; }
    if (l.startsWith('> ')) { para('lead', '', l.slice(2)); i++; continue; }
    if (l.startsWith('```')) { const c = []; i++; while (!L[i].startsWith('```')) c.push(L[i++]); i++; h.push(`<pre class="code">${esc(c.join('\n'))}</pre>`); continue; }
    const pic = /^!\[([\w-]+)\]\((.+)\)(?:\{(?:w=(\d+))? ?(pdf)?\})?\s*$/.exec(l);
    if (pic) { h.push(fig(pic[1], pic[2], pic[3] ? +pic[3] : undefined, !!pic[4])); i++; continue; }
    const adm = /^!(note|tip|caution|warning) (?:(.+?) \| )?(.+)$/.exec(l);
    if (adm) { h.push(`<div class="adm ${adm[1]}"><span class="sig">${adm[1]}</span>${adm[2] ? `<span class="t">${inline(adm[2])}</span> ` : ''}${inline(adm[3])}</div>`); i++; continue; }
    const cls = /^\{([\w -]+)\}$/.exec(l);
    if (cls) { i++; h.push(table(cls[1])); continue; }
    if (l.startsWith('|')) { h.push(table()); continue; }
    if (l.startsWith('%')) {
      const [, w, rest = ''] = /^%(\w+)\s*(.*)$/.exec(l); i++;
      if (w === 'syn') continue;
      if (w === 'goal') para('goal', '', rest);
      else if (w === 'before') para('before', 'Before you start', rest);
      else if (w === 'result') para('result', 'Result', rest);
      else if (w === 'see') para('seealso', 'See also', rest);
      else if (w === 'show') h.push(`{{show:${rest}}}`);
      else if (w === 'ifnot') h.push(`<div class="ifnot"><div class="rh">If it does not work</div>${tbl(['If you see', 'Do this'], rowsOnly(), 'rec')}</div>`);
      else if (w === 'gen') { if (!gen[rest]) throw new Error(`nothing makes "${rest}"`); h.push(gen[rest]()); }
      else throw new Error(`unknown line %${w}`);
      continue;
    }
    if (/^\d+\. /.test(l)) {
      const st = [];
      while (i < L.length && (/^\d+\. /.test(L[i]) || /^ {2}(=>|!!) /.test(L[i]))) {
        const x = L[i++];
        if (/^\d/.test(x)) st.push(inline(x.replace(/^\d+\. /, '')));
        else if (x.startsWith('  => ')) st[st.length - 1] += `<span class="see"><span class="lbl">You should see</span><span>${inline(x.slice(5))}</span></span>`;
        else { const [a, b] = x.slice(5).split(' | '); st[st.length - 1] += `<span class="ifsee"><span class="lbl">If you see</span><span><b>${inline(a)}</b>${/[.:?]$/.test(a) ? '' : ':'} ${inline(b)}</span></span>`; }
      }
      h.push(`<ol class="steps">${st.map(s => `<li>${s}</li>`).join('')}</ol>`); continue;
    }
    if (l.startsWith('- ')) { const b = []; while (i < L.length && L[i].startsWith('- ')) b.push(inline(L[i++].slice(2))); h.push(`<ul class="bul">${b.map(x => `<li>${x}</li>`).join('')}</ul>`); continue; }
    if (l.startsWith('<')) { h.push(l.replace(/<<([^>:]+?)(?:::([^>]+))?>>/g, (_, key, t) => `{{ref:${key}${t ? '|' + esc(t) : ''}}}`)); i++; continue; }
    para('', '', l); i++;
  }
  endTask();
  return h.join('\n').replace(/<p class="">/g, '<p>');
  function rowsOnly() { const r = []; while (i < L.length && L[i].startsWith('|')) r.push(cells(L[i++])); return r; }
}

/** Every chapter of manual/content by its key. `dir`: the folder of another book. `pre`: what is done to a text before it is read. */
export function chaptersOf(gen, dir = 'content', pre = s => s) {
  const by = new Map();
  for (const f of readdirSync(path.join(here, dir)).filter(f => f.endsWith('.md')).sort())
    for (const c of parse(pre(readFileSync(path.join(here, dir, f), 'utf8')), gen)) { if (by.has(c.key)) throw new Error(`two chapters are called ${c.key}`); by.set(c.key, { ...c, file: f }); }
  return by;
}

/** What the text may not hold. */
const VOICE = [['em dash', /\u2014/], ['exclamation mark', /[a-z]!(?!\w)/], ['semicolon', /;/], ['click on', /\bclick on\b/i], ['e.g.', /\be\.g\./i], ['i.e.', /\bi\.e\./i], ['we or our', /\b(we|our|we're|we've)\b/i], ['please', /\bplease\b/i],
  ['emoji', /\p{Extended_Pictographic}/u], ['private address', /\b192\.168\.0\.\d+|[A-Z]:[\\/](?!\\)|@\w+\.\w+/], ['simply', /\b(simply|just|easily|successfully)\b/i]];
export function voice(html) {
  const t = html.replace(/<pre[\s\S]*?<\/pre>|<code>[\s\S]*?<\/code>|<style>[\s\S]*?<\/style>/g, ' ').replace(/<[^>]+>|\{\{[^}]*\}\}/g, ' ').replace(/&[a-z#0-9]+;/g, ' ');
  return VOICE.flatMap(([n, re]) => { const m = t.match(new RegExp(`.{0,50}${re.source}.{0,30}`, re.flags)); return m ? [`${n}: "${m[0].replace(/\s+/g, ' ').trim()}"`] : []; });
}
