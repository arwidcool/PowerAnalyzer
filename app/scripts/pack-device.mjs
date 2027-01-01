// The web app for the unit's SD card: ui/dist-device -> dist-sd/, every file renamed to 8.3 (the unit's FAT32
// reader takes 8.3 names only, firmware src/v3f/Fat32.h) and every reference rewritten. Adds PA.VER, the app's
// version on the card, BATT.TXT, the battery list, and LICENSES.TXT, the licences of the packages and fonts. Fails on any name that does not fit, so a bad card image is never written.
import { readdirSync, readFileSync, writeFileSync, mkdirSync, rmSync, statSync } from 'node:fs';
import { join, dirname, extname, basename } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { createHash } from 'node:crypto';
import { build, parts } from './licences.mjs';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const src = process.argv[2] || 'D:/pio-build/PowerAnalyzer-app/ui/dist-device';
const out = process.argv[3] || 'D:/pio-build/PowerAnalyzer-app/dist-sd';
const version = JSON.parse(readFileSync(join(root, 'ui/package.json'), 'utf8')).version;

const files = [];
(function walk(d) {
  for (const e of readdirSync(d, { withFileTypes: true })) {
    const p = join(d, e.name);
    if (e.isDirectory()) walk(p); else files.push(p);
  }
})(src);

const EXT = { '.html': 'HTM', '.js': 'JS', '.css': 'CSS', '.wasm': 'WSM', '.woff2': 'WF2', '.txt': 'TXT' };
const used = new Set(['PA.VER', 'BATT.TXT', 'LICENSES.TXT']);
const map = new Map();
function short(p) {
  const b = basename(p), x = extname(b).toLowerCase(), e = EXT[x];
  if (!e) throw new Error(`pack-device: the unit does not serve ${b}`);
  let stem;
  if (b === 'index.html') stem = 'INDEX';
  else if (x === '.js') stem = 'APP';
  else if (x === '.css') stem = 'APP';
  else if (x === '.wasm') stem = 'ENGINE';
  else if (/^barlow-latin-(\d+)/.test(b)) stem = 'BAR' + b.match(/^barlow-latin-(\d+)/)[1];
  else if (/^jetbrains-mono-latin-(\d+)/.test(b)) stem = 'JBM' + b.match(/^jetbrains-mono-latin-(\d+)/)[1];
  else if (/LICENSE-Barlow/i.test(b)) stem = 'LICBAR';
  else if (/LICENSE-JetBrains/i.test(b)) stem = 'LICJBM';
  else stem = b.replace(/[^A-Za-z0-9]/g, '').slice(0, 6).toUpperCase();
  let name = `${stem}.${e}`, k = 1;
  while (used.has(name)) name = `${stem.slice(0, 6)}${k++}.${e}`;
  if (!/^[A-Z0-9]{1,8}\.[A-Z0-9]{1,3}$/.test(name)) throw new Error(`pack-device: ${name} is not 8.3`);
  used.add(name);
  return name;
}
for (const f of files) map.set(f, short(f));

rmSync(out, { recursive: true, force: true });
mkdirSync(out, { recursive: true });
const names = [...map.entries()].map(([f, n]) => [basename(f), n]).sort((a, b) => b[0].length - a[0].length);
const text = new Set(['.HTM', '.JS', '.CSS']);
// Every reference carries the content hash of the file it points at (APP.JS?v=1a2b3c4d), so a browser never runs a
// cached file from an older card: the names stay 8.3 and fixed, the address changes with the content. Files are
// written leaves first (fonts, wasm, then CSS, JS, INDEX.HTM last) so each hash covers the rewritten content.
const ORDER = ['.WSM', '.WF2', '.TXT', '.CSS', '.JS', '.HTM'];
const hash = new Map();
const manifest = [];
const todo = [...map].sort((a, b) => ORDER.indexOf(extname(a[1])) - ORDER.indexOf(extname(b[1])));
for (const [f, n] of todo) {
  let buf = readFileSync(f);
  if (text.has(extname(n))) {
    let s = buf.toString('utf8');
    // Whole file references only: the name must sit after a quote, ( or / and before a quote, ) or ?.
    // A bare substring match also hits code (style.css in `e.style.cssText`).
    for (const [from, to] of names) {
      const esc = from.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
      const v = hash.get(to);
      s = s.replace(new RegExp(`(?<=["'\`(/])${esc}(?=["'\`)?#])`, 'g'), v ? `${to}?v=${v}` : to);
    }
    buf = Buffer.from(s, 'utf8');
  }
  const sha = createHash('sha256').update(buf).digest('hex');
  hash.set(n, sha.slice(0, 8));
  writeFileSync(join(out, n), buf);
  manifest.push({ file: n, bytes: buf.length, sha256: sha });
}
// Browsers ask every site for /favicon.ico; without one each load logs a 404. The app's icon goes on the card.
{
  const ico = readFileSync(join(root, 'src-tauri/icons/icon.ico'));
  writeFileSync(join(out, 'FAVICON.ICO'), ico);
  manifest.push({ file: 'FAVICON.ICO', bytes: ico.length, sha256: createHash('sha256').update(ico).digest('hex') });
}
// The battery list, read by the app on the unit and by the unit's own screen.
{
  const { TYPES } = await import(pathToFileURL(join(root, 'ui/src/state/batttypes.ts')).href);
  const { BATT_FILE, encodeBatts } = await import(pathToFileURL(join(root, 'ui/src/state/battfile.ts')).href);
  const buf = Buffer.from(encodeBatts(TYPES), 'utf8');
  writeFileSync(join(out, BATT_FILE), buf);
  manifest.push({ file: BATT_FILE, bytes: buf.length, sha256: createHash('sha256').update(buf).digest('hex') });
}
// The licences ask for their text to come along. A package without one stops here.
{
  const buf = Buffer.from(build(parts(join(src, '../node_modules'))), 'utf8');
  writeFileSync(join(out, 'LICENSES.TXT'), buf);
  manifest.push({ file: 'LICENSES.TXT', bytes: buf.length, sha256: createHash('sha256').update(buf).digest('hex') });
}
const ver = { app: 'PowerAnalyzer', version, built: new Date().toISOString(), files: manifest };
writeFileSync(join(out, 'PA.VER'), JSON.stringify(ver, null, 1));
let total = 0;
for (const m of manifest) { total += m.bytes; console.log(`${m.file.padEnd(12)} ${String(m.bytes).padStart(9)}`); }
console.log(`${manifest.length} files, ${total} bytes -> ${out}`);
