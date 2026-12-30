// The web app updates itself from the unit's own page (no desktop app): headless Chrome opens the web app the mock
// unit serves, Help > Check for updates, picks every file of the new web app, and the page runs begin, files,
// commit (ui/src/update/unit.ts). Then a reload must show the new version. Screenshots of the dialog are saved.
//   node scripts/test/webapp-browser.mjs <old card image> <new card image>
import { spawn } from 'node:child_process';
import { createRequire } from 'node:module';
import { readdirSync, readFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const require = createRequire((process.env.USERPROFILE || process.env.HOME) + '/Documents/BetterSPICE/ui/x.js'); // puppeteer-core, read only
const puppeteer = require('puppeteer-core');
const root = join(dirname(fileURLToPath(import.meta.url)), '../..');
const [OLD, NEW] = process.argv.slice(2);
if (!OLD || !NEW) { console.error('webapp-browser <old card> <new card>'); process.exit(2); }
const PORT = 5322, BASE = `http://127.0.0.1:${PORT}`, SHOTS = 'D:/pio-build/PowerAnalyzer-app/upd';
const vn = JSON.parse(readFileSync(join(NEW, 'PA.VER'), 'utf8')).version;
let fails = 0;
const result = (name, ok, detail = '') => { if (!ok) fails++; console.log(`${ok ? 'PASS' : 'FAIL'} ${name}${detail ? ': ' + detail : ''}`); };
const wait = ms => new Promise(r => setTimeout(r, ms));

const mock = spawn(process.execPath, [join(root, 'scripts/serve-sd.mjs'), '--card', 'D:/pio-build/PowerAnalyzer-app/card-sim', '--from', OLD, '--fresh', '--port', String(PORT)],
  { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
mock.stdout.on('data', d => process.stdout.write(`  mock: ${d}`));
const exited = new Promise(r => mock.on('exit', r));
let browser;
try {
  for (let i = 0; i < 50; i++) { try { await fetch(`${BASE}/PA.VER`); break; } catch { await wait(100); } }
  browser = await puppeteer.launch({ executablePath: 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: true });
  const p = await browser.newPage();
  await p.setViewport({ width: 1600, height: 900 });
  const errs = [];
  p.on('pageerror', e => errs.push(e.message));
  await p.goto(`${BASE}/?demo`, { waitUntil: 'load' }); await wait(1500);
  await p.click('button.mbtn[data-menu="Help"]'); await wait(200);
  const items = await p.$$eval('.drop button.it', bs => bs.map(b => b.innerText.trim()));
  const idx = items.findIndex(t => t.startsWith('Check for updates'));
  result('Help has Check for updates', idx >= 0, items.join(' | '));
  if (idx >= 0) (await p.$$('.drop button.it'))[idx].click();
  await wait(800);
  const rows = await p.$$eval('table.meas tr', trs => trs.map(t => t.innerText.replace(/\s+/g, ' ').trim()));
  console.log(`  dialog: ${rows.join(' / ')}`);
  await p.screenshot({ path: `${SHOTS}/update-dialog-device.png` });
  const input = await p.$('input[type=file]');
  result('file picker present', !!input);
  await input.uploadFile(...readdirSync(NEW).map(f => join(NEW, f)));
  let text = '';
  for (let i = 0; i < 40; i++) {
    await wait(250);
    text = await p.$eval('.dlg', d => d.innerText);
    if (/on the card/.test(text) || (await p.$('.update-err'))) break;
  }
  await p.screenshot({ path: `${SHOTS}/update-dialog-device-done.png` });
  const err = await p.$eval('.update-err', e => e.innerText).catch(() => '');
  result('page uploaded and committed the new web app', new RegExp(`Web app ${vn.replace(/\./g, '\\.')} on the card`).test(text), err || text.split('\n').slice(-4).join(' / '));
  const card = await (await fetch(`${BASE}/PA.VER`)).json();
  result('unit serves the new version', card.version === vn, card.version);
  await p.reload({ waitUntil: 'load' }); await wait(1200);
  const js = await p.evaluate(() => [...document.scripts].map(s => s.src).join(' '));
  const want = readFileSync(join(NEW, 'INDEX.HTM'), 'utf8').match(/APP\.JS\?v=[0-9a-f]{8}/)?.[0] ?? 'none';
  result('reload loads the new APP.JS', js.includes(want), `${want} in ${js}`);
  result('no page errors', errs.length === 0, errs.join(' | '));
} catch (e) {
  result('test ran', false, String(e?.stack ?? e));
} finally {
  if (browser) await browser.close();
  mock.kill(); await exited;
}
console.log(fails ? `${fails} FAILED` : 'ALL PASS');
process.exit(fails ? 1 : 0);
