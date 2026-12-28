#!/usr/bin/env node
// Uses the guide in the running app as a reader does: places, search, links, history, find, pictures, Show me, windows, phone.
// Needs the dev server, see page.mjs.   node manual/guidecheck.mjs [folder for pictures]
import path from 'node:path';
import { open, run, sleep } from './page.mjs';
import * as S from './screens.mjs';
const out = process.argv[2]; let bad = 0;
const ok = (name, v, more = '') => { console.log(`${v ? 'ok  ' : 'FAIL'} ${name}${more !== '' ? `: ${more}` : ''}`); if (!v) bad++; };
const { browser, page, errors, ev } = await open({ w: 1600, h: 1000 });
const loads = []; page.on('request', r => { if (/assets\/guide/.test(r.url()) && !/import/.test(r.url())) loads.push(r.url().split('/').pop()); });
const pic = async n => { if (out) await page.screenshot({ path: path.join(out, `${n}.png`) }); };
const q = s => ev(s => { const e = document.querySelector(s); return e ? { text: e.textContent.replace(/\s+/g, ' ').trim().slice(0, 200), w: e.getBoundingClientRect().width } : null; }, s);
const at = () => ev(() => { const a = document.querySelector('.gd-article'); return a ? `${a.dataset.unit}/${a.dataset.target}` : document.querySelector('.gd-contents') ? 'contents' : document.querySelector('.gd-hits') ? 'hits' : ''; });
await S.outputOn(page); await sleep(2500);
ok('nothing of the guide is loaded at the start', loads.length === 0, loads.join());
const fps0 = await ev(() => new Promise(r => { let n = 0; const t = performance.now(); (function f() { n++; if (performance.now() - t < 2000) requestAnimationFrame(f); else r(n / 2); })(); }));
await run(page, 'help.guide'); await page.waitForSelector('.gd-contents', { timeout: 8000 }); ok('Help > Guide opens the contents', await at() === 'contents'); ok('only the text came', loads.join() === 'guide.txt', loads.join()); await pic('g1-contents');
await page.click('.gd-front button:nth-of-type(1)'); await sleep(400); ok('a page opens', (await at()).startsWith('start/'));
await page.click('.gd-article a'); await sleep(600); const a1 = await at(); ok('a link goes on', !a1.startsWith('start/'), a1);
await page.keyboard.down('Alt'); await page.keyboard.press('ArrowLeft'); await sleep(250); const a2 = await at(); await page.keyboard.press('ArrowRight'); await page.keyboard.up('Alt'); await sleep(250); ok('Alt+Left goes back and Alt+Right on', a2.startsWith('start/') && await at() === a1, `${a2} ${await at()}`);
await page.type('.gd-search input', 'sleep current'); await sleep(300); ok('search finds', (await ev(() => document.querySelectorAll('.gd-hit').length)) > 5); await pic('g2-search');
await page.keyboard.press('Enter'); await sleep(500); ok('Enter opens the first, with its words marked', /of/.test((await q('.gd-count'))?.text ?? ''), `${await at()} ${(await q('.gd-count'))?.text}`);
await page.keyboard.press('Enter'); await page.keyboard.press('Escape'); await sleep(150); ok('Esc closes find first', !(await q('.gd-find')) && !!(await q('.guide-root')));
const held = await ev(() => __m.view.hold.value); await page.focus('.gd-main'); await page.keyboard.press('Space'); await sleep(100); ok('Space in the guide does not pause the plot', await ev(() => __m.view.hold.value) === held);
// pictures
await ev(() => { [...document.querySelectorAll('.gd-front button, .gd-btn')].find(b => b.textContent === 'Contents').click(); }); await sleep(200); await ev(() => [...document.querySelectorAll('.gd-chs button')].find(b => /The plot$|The plot/.test(b.textContent)).click()); await sleep(1500);
const p = await ev(() => [...document.querySelectorAll('.gd-article img')].map(i => [i.complete && i.naturalWidth, i.getBoundingClientRect().width])); ok('pictures show', p.length > 1 && p.every(x => x[0] > 100), JSON.stringify(p)); await pic('g3-plot');
await page.click('.gd-article img'); await sleep(150); ok('a click shows one in full', await ev(() => !!document.querySelector('.gd-zoom'))); await page.click('.gd-article img');
// F1 while the guide is open, and on the guide itself
const over = async s => { const r = await ev(s => { const b = document.querySelector(s).getBoundingClientRect(); return [b.x + b.width / 2, b.y + b.height / 2]; }, s); await page.mouse.move(r[0] + 2, r[1]); await page.mouse.move(...r); };
await over('.rauto'); await page.keyboard.press('F1'); await sleep(400); ok('F1 moves the open guide', /^bar\//.test(await at()), await at()); await pic('g4-f1');
ok('the row is marked', await ev(() => !!document.querySelector('tr.gd-flash')));
await over('.gd-article'); await page.keyboard.press('F1'); await sleep(200); ok('F1 on the guide goes to its search', await ev(() => document.activeElement?.type === 'search'));
// Show me
await ev(() => { const t = [...document.querySelectorAll('.gd-t2')].find(b => /How it measures/.test(b.textContent)); t.click(); }); await sleep(400); await ev(() => document.querySelector('[data-show="ranges"]').click()); await sleep(400);
const fr = await ev(() => { const f = document.querySelector('.showme')?.getBoundingClientRect(), r = document.querySelector('.rngb').getBoundingClientRect(); return f && Math.abs(f.x + 4 - r.x) < 2 && Math.abs(f.width - 8 - r.width) < 2; }); ok('Show me frames the control', fr); await pic('g5-showme'); await sleep(4000); ok('the frame goes', !(await q('.showme')));
for (const id of await ev(() => __paHelp.load().then(l => Object.keys(l.shows)))) { const n = await ev(async id => { const l = await __paHelp.load(); const u = l.units.find(u => u.html.includes(`data-show="${id}"`)); return u ? u.key : null; }, id); ok(`Show me "${id}" is in the text`, !!n, n ?? ''); }
// over a dialog
await run(page, 'settings'); await sleep(400); await over('.dlg .srow .nm'); await page.keyboard.press('F1'); await sleep(500); ok('F1 over a dialog', /^settings\//.test(await at()) && !!(await q('.dlg')), await at()); await pic('g6-dialog'); await page.keyboard.press('Escape'); await sleep(200); ok('Esc closes the guide, not the dialog', !(await q('.guide-root')) && !!(await q('.dlg'))); await page.keyboard.press('Escape'); await sleep(200); ok('Esc then closes the dialog', !(await q('.dlg')));
// typing
await page.click('.ibar .setbtn'); await sleep(300); await page.keyboard.press('F1'); await sleep(500); ok('F1 while typing a voltage', /^dialogs\//.test(await at()), await at()); await page.keyboard.press('Escape'); await sleep(100); await page.keyboard.press('Escape'); await sleep(100);
await page.keyboard.press('?'); await sleep(300); ok('? opens the shortcuts', /Keyboard shortcuts/.test((await q('.dlg'))?.text ?? '')); ok('F1 is fixed there', await ev(() => document.querySelector('.keyrow[data-id="help.guide"] .key').disabled)); await page.keyboard.press('Escape');
// the bottom panel
await run(page, 'help.guide'); await sleep(300); await page.click('[aria-label="Tab of the bottom panel"]'); await sleep(700); ok('as a tab of the bottom panel', !!(await q('.dockbody .guide-root')) && !!(await q('.gtab.on')) && !(await q('.guide-float'))); await pic('g7-dock');
await page.click('.dkinds button:nth-of-type(1)'); await sleep(250); ok('another tab in front', !(await q('.guide-root')) && !!(await q('.gtab'))); await page.click('.gtab'); await sleep(250); ok('and back', !!(await q('.dockbody .guide-root')));
// its own window
const [w] = await Promise.all([new Promise(r => browser.once('targetcreated', t => r(t.page()))), page.click('[aria-label="Own window"]')]); await sleep(1200); const inW = await w.evaluate(() => ({ n: document.querySelectorAll('.guide-root').length, css: getComputedStyle(document.querySelector('.gd-main')).overflowY })); ok('in its own window, with its styles', inW.n === 1 && inW.css === 'auto', JSON.stringify(inW)); if (out) await w.screenshot({ path: path.join(out, 'g8-window.png') });
await over('.zero-big'); await page.keyboard.press('F1'); await sleep(500); ok('F1 in the main window moves it', await w.evaluate(() => document.querySelector('.gd-article')?.dataset.unit) === 'bar'); await ev(() => __paHelp.close()); await sleep(500); ok('closed', !(await q('.guide-root')) && !(await q('.gtab')));
await page.evaluate(() => { __m.gstate.guideMode.value = 'float'; });
// F1 in a pane's own window
{ const [v] = await Promise.all([new Promise(r => browser.once('targetcreated', t => r(t.page()))), ev(() => { __m.pop.openPart('side'); })]); await sleep(1000); const r = await v.evaluate(() => { const b = document.querySelector('.stabrow button.on').getBoundingClientRect(); return [b.x + 8, b.y + 8]; }); await v.bringToFront(); await v.mouse.move(r[0] + 2, r[1]); await v.mouse.move(...r); await v.keyboard.press('F1'); await sleep(700); ok('F1 in a pane of its own window opens there', await v.evaluate(() => document.querySelector('.guide-float .gd-article')?.dataset.unit) === 'right', await v.evaluate(() => document.querySelector('.guide-float')?.textContent.slice(0, 60) ?? 'no guide')); await ev(() => { __paHelp.close(); __m.pop.closePart('side'); }); await sleep(300); await page.bringToFront(); }
// themes
for (const t of ['light', 'slate']) { await run(page, `theme.${t}`); await run(page, 'help.guide'); await sleep(500); await pic(`g9-${t}`); await ev(() => __paHelp.close()); }
await run(page, 'theme.dark');
// the frame rate with the guide open
await run(page, 'help.guide'); await sleep(800); const fps1 = await ev(() => new Promise(r => { let n = 0; const t = performance.now(); (function f() { n++; if (performance.now() - t < 2000) requestAnimationFrame(f); else r(n / 2); })(); })); ok('frames a second, before and with the guide open', fps1 > fps0 * 0.9, `${fps0} and ${fps1}`);
// a unit that does not answer
await ev(() => __paHelp.close()); await browser.close();
{ const b = await open({ w: 1400, h: 900 }); await b.page.setRequestInterception(true); let off = true; b.page.on('request', r => (off && /guide\.txt/.test(r.url()) && !/import/.test(r.url()) ? r.abort() : r.continue())); await run(b.page, 'help.guide'); await sleep(1200); const t = await b.ev(() => document.querySelector('.gd-msg')?.textContent ?? ''); ok('says when it does not load', /did not load/.test(t), t); off = false; await b.page.click('.gd-msg button'); await sleep(900); ok('and tries again', await b.ev(() => !!document.querySelector('.gd-contents'))); await b.browser.close(); }
{ const b = await open({ w: 390, h: 800 }); await S.tap(b.page, 'More', '.ph-tabs'); await sleep(200); await b.ev(() => document.querySelector('[data-page="guide"]').click()); await sleep(800); const r = await b.ev(() => { const g = document.querySelector('.guide-float')?.getBoundingClientRect(); return g && [g.width, document.documentElement.scrollWidth]; }); ok('on a phone it fills the screen', r && r[0] === 390 && r[1] <= 390, String(r)); if (out) await b.page.screenshot({ path: path.join(out, 'g10-phone.png') }); await b.ev(() => [...document.querySelectorAll('.gd-chs button')].find(x => /instrument bar/.test(x.textContent)).click()); await sleep(900); if (out) await b.page.screenshot({ path: path.join(out, 'g11-phone.png') }); await b.browser.close(); }
const e = errors.filter(x => !/404|Failed to load/.test(x)); ok('no page errors', !e.length, e.slice(0, 3).join(' / '));
console.log(bad ? `${bad} FAILED` : 'all good'); process.exit(bad ? 1 : 0);
