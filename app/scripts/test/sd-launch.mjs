// The SD card build launches from the mock unit (scripts/serve-sd.mjs --card, served as the firmware will): the page
// loads, the engine wasm comes as application/wasm, no console errors, demo data draws on the plot. Headless Chrome.
//   node scripts/test/sd-launch.mjs <card image> [shot.png]
// The demo link is forced with ?demo: the mock has no /ws/scpi or /ws/stream (no board). A plain load is also made
// and its messages listed: there the WebSocket failures are expected and reported, not counted.
import { spawn } from 'node:child_process';
import { createRequire } from 'node:module';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const require = createRequire((process.env.USERPROFILE || process.env.HOME) + '/Documents/BetterSPICE/ui/x.js'); // puppeteer-core, read only
const puppeteer = require('puppeteer-core');
const root = join(dirname(fileURLToPath(import.meta.url)), '../..');
const [IMG, SHOT = 'D:/pio-build/PowerAnalyzer-app/upd/sd-launch.png'] = process.argv.slice(2);
if (!IMG) { console.error('sd-launch <card image> [shot.png]'); process.exit(2); }
const PORT = 5322, BASE = `http://127.0.0.1:${PORT}`;
let fails = 0;
const result = (name, ok, detail = '') => { if (!ok) fails++; console.log(`${ok ? 'PASS' : 'FAIL'} ${name}${detail ? ': ' + detail : ''}`); };

const mock = spawn(process.execPath, [join(root, 'scripts/serve-sd.mjs'), '--card', 'D:/pio-build/PowerAnalyzer-app/card-sim', '--from', IMG, '--fresh', '--port', String(PORT)],
  { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
mock.stdout.on('data', d => process.stdout.write(`  mock: ${d}`));
const exited = new Promise(r => mock.on('exit', r));
let browser;
try {
  for (let i = 0; i < 50; i++) { try { await fetch(`${BASE}/PA.VER`); break; } catch { await new Promise(r => setTimeout(r, 100)); } }
  browser = await puppeteer.launch({ executablePath: 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: true });

  async function load(q) {
    const p = await browser.newPage();
    await p.setViewport({ width: 1600, height: 900 });
    const log = [], wasm = [], bad = [];
    p.on('pageerror', e => log.push('pageerror ' + e.message));
    p.on('console', m => { if (m.type() === 'error' || m.type() === 'warn') log.push(`${m.type()} ${m.text()}`); });
    p.on('response', r => {
      if (/\.wsm/i.test(r.url())) wasm.push(`${r.status()} ${r.headers()['content-type']}`);
      if (r.status() >= 400) bad.push(`${r.status()} ${r.url()}`);
    });
    await p.goto(BASE + '/' + q, { waitUntil: 'load', timeout: 20000 });
    await new Promise(r => setTimeout(r, 3000));
    return { p, log, wasm, bad };
  }

  const a = await load('?demo');
  result('page loads', (await a.p.title()) !== '' || (await a.p.$('body')) !== null, await a.p.title());
  result('engine wasm is application/wasm', a.wasm.length > 0 && a.wasm.every(w => w === '200 application/wasm'), a.wasm.join(', ') || 'not requested');
  result('no failed requests', a.bad.length === 0, a.bad.join(', '));
  result('no console errors', a.log.length === 0, a.log.join(' | '));
  // demo data draws: the plot canvas holds more than one colour
  const drawn = await a.p.evaluate(() => {
    const c = document.querySelector('.canvas .plot canvas') ?? document.querySelector('canvas');
    if (!c) return 'no canvas';
    const g = c.getContext('2d'); if (!g) return 'no 2d';
    const d = g.getImageData(0, 0, c.width, c.height).data, seen = new Set();
    for (let i = 0; i < d.length; i += 4 * 97) seen.add((d[i] << 16) | (d[i + 1] << 8) | d[i + 2]);
    return seen.size;
  });
  result('demo data draws on the plot', typeof drawn === 'number' && drawn > 8, `${drawn} colours sampled`);
  const readout = await a.p.evaluate(() => document.querySelector('.side')?.innerText.replace(/\s+/g, ' ').slice(0, 120) ?? '');
  console.log(`  readings: ${readout}`);
  await a.p.screenshot({ path: SHOT });
  console.log(`  shot: ${SHOT}`);

  const b = await load('');
  console.log(`  plain load (no board, WebSocket errors expected): ${b.log.join(' | ') || 'no messages'}`);
  result('plain load: wasm and files served', b.bad.length === 0 && b.wasm.every(w => w === '200 application/wasm'), b.bad.join(', '));
} catch (e) {
  result('test ran', false, String(e?.stack ?? e));
} finally {
  if (browser) await browser.close();
  mock.kill(); await exited;
}
console.log(fails ? `${fails} FAILED` : 'ALL PASS');
process.exit(fails ? 1 : 0);
