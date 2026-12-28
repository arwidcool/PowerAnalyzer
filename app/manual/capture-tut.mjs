#!/usr/bin/env node
// The tutorials, run step by step in the app with its demo signal: prints what each step shows and takes a cropped picture
// after each stage. Also the how-to pictures, the numbered window picture and the status bar in two halves.
// Needs the dev server, see page.mjs.   node manual/capture-tut.mjs
import { readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { imgDir } from './lib.mjs';
import { open, run, sleep } from './page.mjs';
import * as S from './screens.mjs';

const metaFile = path.join(imgDir, 'meta.json'), meta = JSON.parse(readFileSync(metaFile, 'utf8'));
let browser, page, ev;
const say = (k, v) => console.log(`${k}: ${v}`);
async function fresh() { if (browser) await browser.close(); ({ browser, page, ev } = await open({ w: 1500, h: 940, k: 2 })); }
const box = (sels, pad = 0) => ev((sels, pad) => {
  let r = null;
  for (const s of sels) for (const e of document.querySelectorAll(s)) { const b = e.getBoundingClientRect(); if (b.width < 4 || b.height < 4) continue; r = r ? { l: Math.min(r.l, b.left), t: Math.min(r.t, b.top), r: Math.max(r.r, b.right), b: Math.max(r.b, b.bottom) } : { l: b.left, t: b.top, r: b.right, b: b.bottom }; }
  return r && { x: Math.round(Math.max(0, r.l - pad)), y: Math.round(Math.max(0, r.t - pad)), width: Math.round(r.r - r.l + 2 * pad), height: Math.round(r.b - r.t + 2 * pad) };
}, sels, pad);
async function shot(name, sels, clipOf) {
  const clip = clipOf ?? await box([].concat(sels));
  if (!clip) throw new Error(`${name}: not there ${sels}`);
  clip.width = Math.min(clip.width, 1500 - clip.x); clip.height = Math.min(clip.height, 940 - clip.y);
  await page.screenshot({ path: path.join(imgDir, name + '.png'), clip, captureBeyondViewport: false });
  meta[name] = { w: clip.width, h: clip.height }; writeFileSync(metaFile, JSON.stringify(meta, null, 1) + '\n'); say('picture', `${name} ${clip.width}x${clip.height}`);
}
const away = () => page.mouse.move(2, 2);
const text = sel => ev(s => document.querySelector(s)?.textContent.replace(/\s+/g, ' ').trim() ?? '-', sel);
const status = () => text('.status');
const click = async (t, root = 'body') => { if (!(await S.tap(page, t, root))) throw new Error(`no button "${t}" in ${root}`); await sleep(400); };
async function setValue(aria, value) {
  await page.click(`.ibar .setbtn[aria-label="${aria}"]`); await sleep(500);
  const i = await page.$('.setwin input'); await i.click({ count: 3 }); await page.keyboard.type(value); await sleep(200);
  const ok = await ev(() => { const b = [...document.querySelectorAll('.setwin button')].find(b => /^Set\b/.test(b.textContent.trim())); b?.click(); return b?.textContent.trim(); });
  say(`${aria} button`, ok); await sleep(600);
}
const outButton = () => text('.ibar .outblk');
const press = async aria => { await ev(a => { const b = [...document.querySelectorAll('button')].find(b => (b.getAttribute('aria-label') || b.title || '').startsWith(a)); b?.click(); }, aria); await sleep(700); };
const left3 = async name => shot(name, null, await box(['.ibar .outblk', '.ibar .vblk']));

// `node manual/capture-tut.mjs end` takes only the last part.
if (process.argv[2] !== 'end') {
// ---- Your first measurement
await fresh();
await sleep(2500);
say('first: at connect, button', await outButton());
if (/Output off/.test(await outButton())) await press('Output off');
say('first: button now', await outButton());
await setValue('Current limit', '200 mA'); await setValue('Set voltage', '3.3'); await away(); await sleep(500);
say('first: bar', await text('.ibar .rd-v') + ' | ' + await text('.ibar .rd-i'));
await left3('tf-set');
await press('Output on'); await sleep(5000); await away();
say('first: after on', await outButton() + ' | ' + await text('.ibar .rd-i'));
await left3('tf-on');
await S.side(page, 'Statistics'); await run(page, 'edit.resetTotals'); await sleep(2000);
await press('Pause the plot'); await sleep(500); say('first: paused', await text('.ibar .plotb'));
await click('Copy', '.lib'); say('first: toast', await text('.toasts'));
await press('Follow live');

// ---- Measure sleep current
await press('Output off'); await run(page, 'unit.zero'); await sleep(9000);
say('sleep: status after zero', (await status()).match(/Zero\s*\S+( \S+)?/)?.[0]);
say('sleep: toast', await text('.toasts'));
await shot('ts-zero', '.ibar .zerob');
await press('Output on'); await sleep(6000);
await ev(() => { __m.view.win.value = 20; }); await sleep(22000); await away();
say('sleep: current block', await text('.ibar .rd-i'));
await shot('ts-sleep', '.ibar .rd-i');
await ev(() => { __m.view.logI.value = true; }); await sleep(1500);
await S.side(page, 'Pulses'); await sleep(1500); say('sleep: pulses', await text('.side .sset'));
await S.side(page, 'Battery'); await sleep(800); say('sleep: battery', await text('.side .sset'));
await ev(() => { __m.view.logI.value = false; __m.view.win.value = 2; });

// ---- A sleeping board
await press('Output off'); await setValue('Current limit', '200 mA'); await setValue('Set voltage', '3.0'); await away(); await sleep(800);
say('board: bar', await text('.ibar .rd-v') + ' | ' + await text('.ibar .rd-i'));
await left3('tb-set');
await setValue('Set voltage', '3.3');

// ---- Record and export
await fresh(); await S.outputOn(page); await sleep(6000);
await ev(() => { __m.rec.recMode.value = 'timed'; __m.rec.recLength.value = 10; }); await sleep(500); await away();
say('record: controls', await text('.ibar .ctl'));
await shot('tr-rec', '.ibar .ctl');
await run(page, 'rec.toggle'); await sleep(13500);
await S.side(page, 'Record'); await sleep(800); await away();
say('record: tabs', await text('.tabs, .ptabs'));
await shot('rectab', null, { x: 0, y: 0, width: 1500, height: 940 });
await press('Cursors'); await sleep(300);
const c = await box(['.plot-in canvas']);
await page.mouse.click(c.x + c.width * 0.35, c.y + 90); await page.keyboard.down('Shift'); await page.mouse.click(c.x + c.width * 0.6, c.y + 90); await page.keyboard.up('Shift'); await sleep(700); await away();
say('record: cursors', await text('.side .sset'));
await shot('tr-cursors', '.canvas');
await page.mouse.move(c.x + c.width * 0.35, c.y + 120); await page.mouse.down(); await page.mouse.move(c.x + c.width * 0.6, c.y + 120, { steps: 6 }); await page.mouse.up(); await sleep(800); await away();
say('record: selection', await text('.seltool'));
await run(page, 'file.export'); await sleep(800); say('record: export', await text('.dlg')); await page.keyboard.press('Escape');

// ---- Catch an event
await fresh(); await S.outputOn(page); await sleep(6000);
await run(page, 'view.win.2').catch(() => {});
await press('Trigger settings'); await sleep(800); await ev(() => __m.dock.setPaneSize('dock', 300)); await sleep(500);
await click('I', '.trigdock'); await click('Edge', '.trigdock'); await click('Rise', '.trigdock'); await click('Single', '.trigdock');
const field = async (label, value) => { const h = await ev((l) => { const r = [...document.querySelectorAll('.trigdock .frow')].find(r => r.firstElementChild?.textContent.trim() === l); const i = r?.querySelector('input'); if (!i) return false; i.focus(); i.select(); return true; }, label); if (!h) throw new Error(`no field ${label}`); await page.keyboard.type(value); await page.keyboard.press('Enter'); await sleep(400); };
await field('Level', '50'); await field('Length', '40 ms'); await field('Before trigger', '20');
await away(); say('trigger: panel', await text('.trigdock'));
await shot('trigdock', '.dock');
await click('Arm', '.trigdock'); await sleep(5000); await away();
say('trigger: tabs', await text('.tabs, .ptabs'));
await shot('tt-shot', '.canvas');

}
// ---- the window with numbers, the status bar, how-to places
await fresh(); await S.outputOn(page); await sleep(12000); await away();
await ev(() => { __m.view.win.value = 2; }); await S.side(page, 'Pulses'); await S.dock(page, 'Logic'); await sleep(2500);
// a number on each area, at a place with nothing under it
await ev(() => { [[620, 17], [1400, 148], [150, 390], [620, 300], [1300, 580], [755, 800], [1010, 927]].forEach(([x, y], i) => { const d = document.createElement('div'); d.className = 'tour-no'; d.textContent = String(i + 1); d.style.cssText = `position:fixed;left:${x - 15}px;top:${y - 15}px;width:30px;height:30px;border-radius:15px;background:#ff6b00;color:#0d0d0d;font:700 18px/30px Barlow,sans-serif;text-align:center;z-index:99999;border:2px solid #0d0d0d`; document.body.appendChild(d); }); });
await shot('tour-n', null, { x: 0, y: 0, width: 1500, height: 940 });
await ev(() => document.querySelectorAll('.tour-no').forEach(e => e.remove()));
const st = await box(['.status']);
// cut between two items, never through one
const cut = await ev(() => Math.round([...document.querySelector('.status').children].map(e => e.getBoundingClientRect().left).filter(x => x < 760).pop()) - 8);
await shot('statusbar-a', null, { x: 0, y: st.y, width: cut, height: st.height });
await shot('statusbar-b', null, { x: cut, y: st.y, width: 1500 - cut, height: st.height });
await shot('hm-range', null, await box(['.ibar .rngb', '.ibar .zerob']));
await ev(() => { __m.ui.openMenu.value = 'Capture'; }); await sleep(500); await shot('ha-menu', '.menu .drop'); await ev(() => { __m.ui.openMenu.value = null; });
await shot('hw-layout', null, { x: 900, y: 0, width: 600, height: 380 });
await browser.close();
