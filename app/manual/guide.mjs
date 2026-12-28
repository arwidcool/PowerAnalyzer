// The in-app guide (ui/src/shell/guide) from the same chapters. The unit's card holds at most 32 files, of the types its firmware
// knows, so everything is in a few .txt files that are loaded when the guide opens, never at the start:
//   guide.txt     deflated JSON: the chapters, their links, the F1 map (helpmap.mjs), the guide's own styles
//   gdpicN.txt    the pictures of part N one after the other, WebP
import { readFileSync, writeFileSync, mkdirSync, existsSync, readdirSync, rmSync } from 'node:fs';
import { deflateRawSync, inflateRawSync } from 'node:zlib';
import { execFileSync } from 'node:child_process';
import path from 'node:path';
import { here, root, imgDir, sizeOf } from './lib.mjs';
import { RULES, CMD, CMD_PREFIX, TEXT, PLOT } from './helpmap.mjs';
import { SHOWS } from './shows.mjs';

export const guideDir = path.join(root, 'ui/src/assets/guide');
/** The parts that have pictures, a pack each. */
const PACK = { p1: 1, p5: 2, p6: 3, p7: 4 };
export function emitGuide(a, { PARTS, VERSION, DATE }, { check = false } = {}) {
  const packOf = new Map(), order = [];
  const units = a.units.map(u => {
    const pack = PACK[u.part] ?? 1;
    const html = u.html.replace(/<figure data-pdf[\s\S]*?<\/figure>/g, '').replace(/<a class="back" href="#toc">Contents<\/a><a href="#index">Index<\/a>/g, '').replace(/ style="page:[^"]*"/g, '')
      // the manual's class names are also the app's: a prefix keeps them apart
      .replace(/ class="([^"]*)"/g, (_, c) => (c.trim() ? ` class="${c.trim().split(/\s+/).map(x => 'm-' + x).join(' ')}"` : ''))
      .replace(/<img src="img\/([\w-]+)\.png"/g, (_, f) => { if (!packOf.has(f)) { packOf.set(f, pack); order.push(f); } return `<img data-pic="${f}"`; })
      .replace(/\{\{show:([\w-]+)\}\}/g, (_, id) => { if (!SHOWS[id]) throw new Error(`nothing to show for "${id}"`); return `<button class="btn2 sm gd-show" data-show="${id}">Show me</button>`; });
    return { ...u, html, subs: u.subs.map(s => ({ id: s.id, n: s.n, title: s.plain ?? s.title })) };
  });
  const anchors = {};
  for (const u of units) { for (const s of u.subs) anchors[`${u.key}#${s.title}`.toLowerCase()] = s.id; Object.assign(anchors, u.rows); delete u.rows; }
  // the F1 map: every target must be a chapter or a section
  const known = new Set(units.map(u => u.key)), bad = [];
  const test = (to, from) => { if (to[0] !== '@' && !(to.includes('#') ? anchors[to.toLowerCase()] : known.has(to))) bad.push(`${from} -> ${to}`); };
  for (const r of RULES) test(r[1], r[0]);
  for (const [k, v] of [...Object.entries(CMD), ...CMD_PREFIX, ...Object.entries(PLOT)]) test(v, k);
  for (const [t, m] of Object.entries(TEXT)) for (const [k, v] of Object.entries(m)) test(v, `${t} ${k}`);
  if (bad.length) throw new Error(`the F1 map names ${bad.length} sections that are not there:\n  ${bad.join('\n  ')}`);

  const css = readFileSync(path.join(here, 'guide.css'), 'utf8').replace(/\/\*[\s\S]*?\*\//g, '').replace(/\s*\n\s*/g, '\n').trim();
  const parts = PARTS.map(p => ({ id: p.id, roman: p.roman, title: p.title, blurb: p.blurb, chapters: p.chapters }));
  const pics = {}, core = () => JSON.stringify({ version: VERSION, date: DATE, parts, units, anchors, css, rules: RULES, cmd: CMD, cmdPrefix: CMD_PREFIX, text: TEXT, plot: PLOT, shows: SHOWS, pics });
  const file = path.join(guideDir, 'guide.txt');
  if (check) {
    if (!existsSync(file)) return { fresh: false };
    const now = JSON.parse(inflateRawSync(readFileSync(file)).toString('utf8')); Object.assign(pics, now.pics);
    return { fresh: core() === JSON.stringify(now) };
  }
  mkdirSync(guideDir, { recursive: true });
  for (const f of readdirSync(guideDir)) if (/^gdpic\d\.txt$/.test(f)) rmSync(path.join(guideDir, f));
  // Screens hold flat colour and small text: lossless WebP is smaller than JPEG and stays sharp
  execFileSync('python', ['-c', `
import sys, json, io
from PIL import Image
j = json.load(sys.stdin); packs = {}; idx = {}
for f, p in j['list']:
    im = Image.open(j['dir'] + '/' + f + '.png').convert('RGB'); k = 1.0
    w = j['meta'][f]['w']
    if im.width > 1.5 * w: im = im.resize((round(1.5 * w), round(im.height * 1.5 * w / im.width)), Image.LANCZOS)
    best = None
    for o in ({'quality': 70, 'method': 6}, {'lossless': True, 'quality': 90, 'method': 6}):
        b = io.BytesIO(); im.save(b, 'WEBP', **o); b = b.getvalue()
        if best is None or len(b) < len(best): best = b
    d = packs.setdefault(p, bytearray()); idx[f] = [p, len(d), len(best)]; d += best
for p, d in packs.items(): open(j['out'] + '/gdpic%d.txt' % p, 'wb').write(d)
open(j['out'] + '/idx.json', 'w').write(json.dumps(idx))
`], { input: JSON.stringify({ list: order.map(f => [f, packOf.get(f)]), dir: imgDir, out: guideDir, meta: Object.fromEntries(order.map(f => [f, sizeOf(f)])) }), windowsHide: true });
  Object.assign(pics, JSON.parse(readFileSync(path.join(guideDir, 'idx.json'), 'utf8'))); rmSync(path.join(guideDir, 'idx.json'));
  for (const p of Object.values(PACK)) if (!existsSync(path.join(guideDir, `gdpic${p}.txt`))) throw new Error(`picture pack ${p} is empty: take it out of PACK here and of guide/data.ts`);
  const json = core(), z = deflateRawSync(Buffer.from(json, 'utf8'), { level: 9 });
  writeFileSync(file, z);
  const kb = readdirSync(guideDir).map(f => `${f} ${Math.round(readFileSync(path.join(guideDir, f)).length / 1024)} kB`);
  console.log(`guide: ${units.length} units, ${order.length} pictures, text ${Math.round(json.length / 1024)} kB\n  ${kb.join(', ')}`);
  return { units };
}
