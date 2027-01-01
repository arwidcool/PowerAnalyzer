#!/usr/bin/env node
// Takes every picture of the manual from the real app with its demo signal, and commands.json. Pictures go to manual/img with
// meta.json (their size on screen). Needs the dev server: node scripts/ui.mjs dev, see page.mjs for the settings.
//   node manual/capture.mjs            all
//   node manual/capture.mjs plot ibar  only these
// The pictures of the unit's display are made by the display's own program: PA_PANEL_SHOTS = the folder with them.
import { readFileSync, writeFileSync, mkdirSync, existsSync, copyFileSync } from 'node:fs';
import path from 'node:path';
import { imgDir, here } from './lib.mjs';
import { open, run, sleep } from './page.mjs';
import * as S from './screens.mjs';

const only = process.argv.slice(2), want = n => !only.length || only.includes(n);
mkdirSync(imgDir, { recursive: true });
const metaFile = path.join(imgDir, 'meta.json'), meta = existsSync(metaFile) ? JSON.parse(readFileSync(metaFile, 'utf8')) : {};
const K = 2;
let { browser, page, errors, ev } = await open({ w: 1500, h: 940, k: K });
const box = (sels, pad = 0) => ev((sels, pad) => {
  let r = null;
  for (const s of sels) for (const e of document.querySelectorAll(s)) { const b = e.getBoundingClientRect(); if (b.width < 4 || b.height < 4) continue; r = r ? { l: Math.min(r.l, b.left), t: Math.min(r.t, b.top), r: Math.max(r.r, b.right), b: Math.max(r.b, b.bottom) } : { l: b.left, t: b.top, r: b.right, b: b.bottom }; }
  return r && { x: Math.max(0, r.l - pad), y: Math.max(0, r.t - pad), width: Math.min(innerWidth, r.r + pad) - Math.max(0, r.l - pad), height: Math.min(innerHeight, r.b + pad) - Math.max(0, r.t - pad) };
}, sels, pad);
async function shot(name, sels, { pad = 0, h } = {}) {
  if (!want(name)) return;
  const clip = sels ? await box([].concat(sels), pad) : { x: 0, y: 0, width: 1500, height: 940 };
  if (!clip) { console.log(`${name}: NOT THERE ${sels}`); process.exitCode = 1; return; }
  if (h) clip.height = Math.min(clip.height, h);
  for (const k of ['x', 'y', 'width', 'height']) clip[k] = Math.round(clip[k]);
  await page.screenshot({ path: path.join(imgDir, name + '.png'), clip, captureBeyondViewport: false });
  meta[name] = { w: clip.width, h: clip.height }; writeFileSync(metaFile, JSON.stringify(meta, null, 1) + '\n');
  console.log(`${name} ${clip.width} x ${clip.height}`);
}
const close = () => ev(() => { const m = __m; m.ui.dialog.value = null; m.ui.openMenu.value = null; m.view.settingsPage.value = null; });
const away = () => page.mouse.move(2, 2);
// whole pulses only: waits until none is cut at the edge of the plot
const uncut = () => page.waitForFunction(() => { const t = document.querySelector('.side')?.textContent ?? ''; return !/Cut/.test(t) && /Pulse 1/.test(t); }, { timeout: 30000, polling: 50 }).catch(() => console.log('pulses: still cut'));

// ---- the commands of the running app
{
  const list = await ev(() => [...['File', 'Edit', 'View', 'Instrument', 'Capture', 'Analysis', 'Tools', 'Help'].flatMap(m => __m.cmd.menuCommands(m)), ...__m.cmd.allCommands().filter(c => !c.menuPath)].map(c => ({ id: c.id, label: c.label, hotkey: c.defaultHotkey ?? '', menu: c.menuPath ?? '' })).filter(c => !c.id.startsWith('proj.recent.')));
  writeFileSync(path.join(here, 'commands.json'), JSON.stringify(list, null, 0).replace(/\},\{/g, '},\n{') + '\n');
}
await S.outputOn(page); await sleep(12000); await away();
await ev(() => { __m.view.win.value = 2; });
await S.side(page, 'Pulses'); await S.dock(page, 'Logic'); await S.tap(page, 'Decode', '.dock'); await sleep(300); await S.tap(page, 'Read UART', '.dock'); await sleep(6000);
await shot('tour'); await shot('cover'); await shot('first');
await shot('ibar', '.ibar'); await shot('plot', '.canvas');
await shot('left-output', '.lib .sset:nth-of-type(1)'); await shot('left-stats', '.lib .sset:last-of-type'); await uncut(); await shot('right-pulses', '.side .sset:nth-of-type(1)', { h: 512 });
await shot('logic', '.dock');
await S.side(page, 'Battery'); await sleep(600); await uncut(); await shot('right-battery', '.side .sset:nth-of-type(1)', { h: 494 }); await uncut(); await shot('battcard', '.side .sset:nth-of-type(1)', { h: 494 });
await S.side(page, 'Pulses');
await ev(() => { __m.view.win.value = 20; __m.view.logI.value = true; }); await sleep(3500); await shot('sleeplog', '.canvas');
await ev(() => { __m.view.win.value = 2; __m.view.logI.value = false; });
await ev(() => __m.dock.setPaneSize('dock', 300));
for (const [t, n] of [['Histogram', 'histogram'], ['Spectrum', 'spectrum'], ['Math', 'math'], ['Trigger', 'trigdock'], ['Trigger', 'trigdock-ref']]) { await S.dock(page, t); await sleep(1500); await shot(n, '.dock'); }
// captures
await ev(() => { __m.trig.setTrig?.({ level: 0.05, length: 0.04, mode: 'normal' }); }); await S.dock(page, 'Captures'); await run(page, 'trig.arm'); await sleep(9000); await run(page, 'trig.arm'); await page.setViewport({ width: 1800, height: 940, deviceScaleFactor: K }); await sleep(1000); await shot('captures', '.dock'); await page.setViewport({ width: 1500, height: 940, deviceScaleFactor: K }); await sleep(600);
await ev(() => __m.dock.setPaneSize('dock', null)); await S.live(page); await sleep(500);
// a menu
await ev(() => { __m.ui.openMenu.value = 'File'; }); await sleep(300); await shot('menu-file', '.menu .drop', { pad: 0 }); await close();
// the set window
await page.click('.ibar .setbtn[aria-label="Set voltage"]'); await sleep(500); await shot('setwin', '.setwin');
await S.tap(page, 'Battery', '.setwin'); await sleep(500); await shot('battery-pick', '.setwin'); await page.keyboard.press('Escape'); await sleep(200);
// selection card
{
  await ev(() => { __m.view.hold.value = true; }); await sleep(400);
  const b = await box(['.plot-in canvas']); const y = b.y + 90;
  await page.mouse.move(b.x + b.width * 0.45, y); await page.mouse.down(); await page.mouse.move(b.x + b.width * 0.6, y, { steps: 6 }); await page.mouse.up(); await sleep(300); await away();
  if (!(await box(['.seltool']))) await ev(() => { __m.sel.toolSel.value = 'main'; }); await sleep(500);
  await shot('selcard', '.seltool'); await ev(() => { __m.sel.mainSel.value = null; __m.sel.toolSel.value = null; __m.view.hold.value = false; });
}
// arranging
await S.tap(page, 'Layout', '.menu'); await sleep(700); await shot('arrange'); await S.tap(page, 'Done'); await sleep(400);
// dialogs
// Calibrate: the first page with wires. The file with the old calibration goes nowhere.
await ev(() => { window.showSaveFilePicker = async o => ({ name: o.suggestedName, createWritable: async () => ({ write: async () => {}, close: async () => {} }) }); __m.ui.openDialog('calibrate'); });
await sleep(900);
for (const t of ['Next', 'Next', 'Next', 'Save and start']) { await ev(t => [...document.querySelectorAll('.dlg .btn2')].find(b => b.textContent === t)?.click(), t); await sleep(t === 'Next' ? 200 : 1200); }
await shot('calibrate', '.dlg'); await ev(() => __m.ui.closeDialog()); await sleep(300);
for (const [d, n] of [['connect', 'connect'], ['curcal', 'curcal']]) { await ev(d => __m.ui.openDialog(d), d); await sleep(700); await shot(n, '.dlg'); await close(); }
await ev(() => { __m.view.settingsPage.value = 'Protection'; }); await sleep(600); await shot('settings', '.dlg'); await close();
await run(page, 'view.monitor'); await sleep(900); await shot('monitor', '.monwin'); await run(page, 'view.monitor');
// recordings
await S.record(page, 4); await S.side(page, 'Record'); await sleep(800); await shot('rectab');
await run(page, 'file.export'); await sleep(700); await shot('export', '.dlg'); await shot('export-ref', '.dlg'); await close();
await run(page, 'rec.info'); await sleep(600); await shot('recinfo', '.arc-pop'); await page.keyboard.press('Escape'); await sleep(300);
await S.live(page); await ev(async () => { await __m.unit.sendAll(['VOLT 3.0']); }); await sleep(6000); await S.record(page, 4);
await S.side(page, 'Recordings'); await ev(() => __m.dock.setPaneSize('side', 560)); await sleep(4000); await shot('right-recs', '.side .sset:last-of-type'); await ev(() => __m.dock.setPaneSize('side', null)); await sleep(300); await S.tap(page, 'Overlay', '.side'); await sleep(1200); await shot('compare', '.canvas');
await S.live(page); await ev(async () => { await __m.unit.sendAll(['VOLT 3.3']); }); await sleep(300);
// sequence, sweep, start-ups
await run(page, 'cap.sequence'); await sleep(900); await shot('sequence', '.canvas');
 
await run(page, 'cap.sweep'); await sleep(600); await S.tap(page, 'Start sweep'); await sleep(9500); await away(); await shot('sweep', '.canvas');
await run(page, 'cap.boot'); await sleep(500);
await ev(() => { const f = document.querySelector('.bootbar input[aria-label="On time"], .bootbar label:nth-of-type(2) input'); f?.focus(); f?.select(); }); await page.keyboard.type('0.3'); await page.keyboard.press('Enter');
await ev(() => { const f = document.querySelector('.bootbar input[aria-label="Off time"]'); f?.focus(); f?.select(); }); await page.keyboard.type('0.3'); await page.keyboard.press('Enter'); await sleep(200);
await S.tap(page, 'Start', '.bootbar'); await sleep(400); await S.tap(page, 'Start', '.dlg'); await sleep(14000); await away(); await shot('boot', '.canvas');

// ---- parts of the window on their own
// a fresh page: no tabs, references or totals left from above
await browser.close();
{ const before = errors; ({ browser, page, errors, ev } = await open({ w: 1500, h: 940, k: K })); errors.push(...before); }
await S.outputOn(page); await sleep(9000); await S.side(page, 'Pulses'); await S.dock(page, 'Logic'); await sleep(1500); await away();
await shot('statusbar', '.status');
await S.side(page, 'Port'); await sleep(600); await S.tap(page, 'In', '.lib'); await sleep(600); await shot('left-port', '.lib .sset:last-of-type', { h: 228 }); await S.side(page, 'Statistics');
await ev(() => __m.dock.setPaneSize('dock', 300)); await page.setViewport({ width: 1800, height: 940, deviceScaleFactor: K });
for (const [t, n] of [['Faults', 'faults-tab'], ['Hardware', 'hardware-tab'], ['Console', 'console-tab']]) { await S.dock(page, t); await sleep(1500);
  if (n === 'console-tab') { for (const c of ['*IDN?', 'VOLT?', 'CURR:LIM?', 'OUTP?', 'SYST:FAUL?']) { await page.type('.dock input[type=text], .dock input:not([type])', c); await page.keyboard.press('Enter'); await sleep(500); } }
  await shot(n, '.dock'); }
await page.setViewport({ width: 1500, height: 940, deviceScaleFactor: K }); await S.dock(page, 'Logic'); await ev(() => __m.dock.setPaneSize('dock', null));
for (const t of ['Network', 'Measurement', 'Output', 'System']) { await ev(t => { __m.view.settingsPage.value = t; }, t); await sleep(700); await shot('settings-' + t.toLowerCase(), '.dlg'); await close(); }
// one radio burst: its range changes, then its first samples
if (want('rangestrip') || want('zoom-lines')) {
  await S.side(page, 'Pulses'); await sleep(1500); await S.tap(page, 'Next', '.side'); await sleep(800);
  const t0 = await ev(() => { const s = __m.sel.mainSel.value; __m.sel.mainSel.value = null; __m.sel.toolSel.value = null; return s && s.t0 + (s.t1 - s.t0) / 7; });
  const at = async (from, w) => { await ev((t1, w) => { __m.view.liveJump.value = { t1, w }; }, from + w, w); await sleep(1500); await away(); };
  await at(t0 - 0.006, 0.032); await shot('rangestrip', '.canvas');
  await ev(() => __m.stream.setView(400000, 1)); await at(t0 - 0.00006, 0.00025); await shot('zoom-lines', '.canvas'); await ev(() => __m.stream.setView(10000, 1));
  await ev(() => { __m.view.hold.value = false; __m.view.win.value = 2; }); await sleep(500);
}
// the guide, opened with F1 on the plot
if (want('guide-f1')) {
  const b = await box(['.plot-in canvas']); await page.mouse.move(b.x + b.width / 2, b.y + 60); await page.keyboard.press('F1'); await sleep(3000); await shot('guide-f1'); await page.keyboard.press('Escape'); await sleep(400);
}
// the Sleep current layout
if (want('layout-sleep')) { await ev(() => __m.arr.pickLayout('Sleep current')); await sleep(24000); await away(); await shot('layout-sleep'); await ev(() => __m.arr.pickLayout('')); }
// the Send view: two lines over UART and one saved command
if (want('logic-send') || want('logic-port')) {
  await S.dock(page, 'Logic'); await ev(() => __m.dock.setPaneSize('dock', 380)); await page.setViewport({ width: 1800, height: 940, deviceScaleFactor: K }); await sleep(800);
  await ev(() => [...document.querySelectorAll('.dock button')].find(b => b.textContent.trim() === 'Send').click()); await sleep(800);
  for (const t of ['AT', 'AT+GMR']) { await page.click('.lgtxt', { count: 3 }); await page.type('.lgtxt', t); await page.keyboard.press('Enter'); await sleep(900); }
  await page.type('[aria-label="Command name"]', 'Version'); await page.keyboard.press('Enter'); await sleep(600); await away(); await shot('logic-send', '.dock');
  await S.tap(page, 'Show pins', '.dock'); await sleep(500); await away(); await shot('logic-port', '.lgport', { pad: 3 });
}
await browser.close();
// the two update dialogs, as the page on the unit shows them: a second dev server in device mode (PA_DEVICE_URL, `npx vite --mode
// device`), the unit's answers and GitHub's made here. PA_FW_FILE = a .pafw of tools/fw_file.py.
const DEV = process.env.PA_DEVICE_URL;
if (DEV && (want('update-fw') || want('update-app'))) {
  const p = await open({ w: 1500, h: 940, k: K, url: DEV });
  const H = '0'.repeat(64), item = version => ({ version, bytes: 1, sha256: H }), cors = { 'access-control-allow-origin': '*' };
  const answer = {
    '/api/fw': { ok: true, stage: 'idle', what: 'main', pct: 0, err: '', fw: '0.1.79', panel: '0.2.11', loader: 8, back: '0.1.78', hold: '', flash: 960 },
    '/PA.VER': { app: 'PowerAnalyzer', version: '0.1.74', files: [] },
    'latest.json': { tag_name: 'v0.1.80', body: '' },
    'RELEASE.VER': { app: 'PowerAnalyzerRelease', format: 1, version: '0.1.80', page: item('0.1.80'), firmware: { ...item('0.1.80'), board: 'SMU-MAIN-V1', file: 'FW.PAF', main: item('0.1.80'), panel: item('0.2.12') } },
  };
  await p.page.setRequestInterception(true);
  p.page.on('request', q => {
    const u = new URL(q.url()), k = Object.keys(answer).find(k => k.startsWith('/') ? u.pathname === k : u.pathname.endsWith('/' + k));
    if (k) void q.respond({ status: 200, contentType: 'application/json', headers: cors, body: JSON.stringify(answer[k]) }); else void q.continue();
  });
  const dlg = async name => { await p.ev(() => { const w = document.createTreeWalker(document.querySelector('.dlg'), NodeFilter.SHOW_TEXT); for (let n; (n = w.nextNode());) n.nodeValue = n.nodeValue.replace(location.host, '10.77.0.1'); }); const e = await p.page.$('.dlg'); const b = await e.boundingBox(); await p.page.screenshot({ path: path.join(imgDir, name + '.png'), clip: b }); meta[name] = { w: Math.round(b.width), h: Math.round(b.height) }; console.log(`${name} ${meta[name].w} x ${meta[name].h}`); };
  if (want('update-app')) { await run(p.page, 'help.update'); await sleep(2500); await dlg('update-app'); await p.page.keyboard.press('Escape'); await sleep(500); }
  if (want('update-fw') && process.env.PA_FW_FILE) {
    await p.ev(() => __m.ui.openDialog('firmware')); await sleep(800);
    await (await p.page.$('.dlg input[type=file]')).uploadFile(process.env.PA_FW_FILE); await sleep(2500); await dlg('update-fw');
  }
  await p.browser.close();
}
// a fault
if (want('faultbar')) {
  const p = await open({ w: 1500, h: 940, k: K, query: 'demo&e2e&fw=full&fault=ovp' });
  await p.ev(() => __m.unit.sendAll(['CURR:RANG:MID 0.02'])); await sleep(5000);
  await p.page.screenshot({ path: path.join(imgDir, 'faultbar.png'), clip: { x: 0, y: 0, width: 1500, height: 520 } }); meta.faultbar = { w: 1500, h: 520 }; console.log('faultbar 1500 x 520'); await p.browser.close();
}
// a phone
if (want('phone')) {
  const p = await open({ w: 400, h: 860, k: K, query: 'demo&e2e&fw=full' });
  await S.outputOn(p.page); await sleep(6000);
  await p.page.screenshot({ path: path.join(imgDir, 'phone.png') }); meta.phone = { w: 400, h: 860 }; console.log('phone 400 x 860'); await p.browser.close();
}
// the unit's display
const PANEL = process.env.PA_PANEL_SHOTS;
if (PANEL) for (const [n, f] of [['panel-home', '01-home.png'], ['panel-graph', '05-graph.png'], ['panel-stats', '62-stats-selection.png'], ['panel-output', '81-output-relays.png'], ['panel-setv', 'set-v.png'], ['panel-log', '08-log.png'], ['panel-seq', '11-sweep.png'], ['panel-limits', '84-limits.png'], ['panel-io', '13-io.png'], ['panel-system', '95-system.png'], ['panel-batt', 'batt-run.png']]) if (want(n)) { copyFileSync(path.join(PANEL, f), path.join(imgDir, n + '.png')); meta[n] = { w: 480, h: 320 }; console.log(n); }
writeFileSync(metaFile, JSON.stringify(meta, null, 1) + '\n');
const real = errors.filter(e => !/404/.test(e)); if (real.length) { console.log('page errors:', real.slice(0, 5)); process.exitCode = 1; }
