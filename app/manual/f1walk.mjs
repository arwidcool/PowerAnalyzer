#!/usr/bin/env node
// Walks every screen of the running app (screens.mjs), asks for each thing one can point at or tab to where F1 leads, and fails
// when something leads nowhere. Then it presses the real F1 key on a sample. Needs the dev server, see page.mjs.
//   node manual/f1walk.mjs [file for the full list]
import { writeFileSync } from 'node:fs';
import { open, run, sleep } from './page.mjs';
import * as S from './screens.mjs';

const { browser, page, errors, ev } = await open({ w: 1600, h: 1000 });
await S.outputOn(page); await sleep(4000);
await ev(() => globalThis.__paHelp.load());
const seen = new Map(); let total = 0, row = 0; const none = [], coarse = [];
/** Everything that can be pointed at: controls, words with a hint, rows, headings, canvases, and each block of a pane. */
const look = async (name, where = page) => {
  const list = await where.evaluate(async () => {
    const H = globalThis.__paHelp ?? opener.__paHelp, l = await H.load(), out = [];
    const q = 'button,input,select,textarea,a,label,summary,canvas,iframe,[role],[tabindex],[title],[data-cmd],.dd,.frow,.srow,.kv > *,.kcard,h1,h2,h3,h4,th,td,.panel,.sec,.part,p,.mut,.hint';
    // and whatever shows a hand under the pointer, tag or not
    const all = new Set(document.querySelectorAll(q)); for (const e of document.querySelectorAll('div,span,b,i,li,tr,td,svg')) if (/pointer|resize|grab|move/.test(getComputedStyle(e).cursor) && getComputedStyle(e.parentElement).cursor !== getComputedStyle(e).cursor) all.add(e);
    for (const e of all) {
      const r = e.getBoundingClientRect(); if (r.width < 2 || r.height < 2 || e.closest('.guide-root, #splash')) continue;
      const cs = getComputedStyle(e); if (cs.visibility === 'hidden') continue;
      const words = (e.getAttribute('aria-label') || e.title || e.textContent || e.placeholder || '').replace(/\s+/g, ' ').trim().slice(0, 50);
      let path = ''; for (let n = e, i = 0; n && n.tagName !== 'BODY' && i < 3; n = n.parentElement, i++) path = n.tagName.toLowerCase() + (typeof n.className === 'string' && n.className.trim() ? '.' + n.className.trim().split(/\s+/)[0] : '') + (path ? '>' + path : '');
      const h = H.helpAt(l, { el: e, x: r.left + r.width / 2, y: r.top + r.height / 2, doc: document });
      out.push({ path, words, to: h?.to ?? null, rule: h?.rule ?? '', ok: h ? l.unitOfId.has(H.resolveId(l, h.to)) : false });
    }
    return out;
  });
  for (const x of list) {
    const k = `${x.path}|${x.words.replace(/[\d.:]+/g, '#')}|${x.to}`; if (seen.has(k)) continue; seen.set(k, `${name}\t${x.path}\t${x.words}\t${x.to}\t${x.rule}`); total++;
    if (!x.to || !x.ok) none.push(`${name}: ${x.path} "${x.words}" ${x.to ?? ''}`); else if (x.to.includes('|')) row++; else if (!x.to.includes('#')) coarse.push(`${name}: ${x.path} "${x.words}" -> ${x.to}`);
  }
};
const esc = async () => { await page.keyboard.press('Escape'); await sleep(150); await ev(() => { __m.ui.dialog.value = null; __m.ui.openMenu.value = null; __m.view.settingsPage.value = null; }); await sleep(80); };
const cmd = async (id, name = id, ms = 700) => { await run(page, id); await sleep(ms); await look(name); };

for (const [n, f, c] of S.SCREENS) { await f(page); await sleep(350); await look(n); await c?.(page); await sleep(60); }
// fly-outs of the menus
for (const [m, sub] of [['View', 'Readouts'], ['View', 'Move plot'], ['View', 'Theme'], ['View', 'Tracks'], ['File', 'Open recent']]) { await ev(m => { __m.ui.openMenu.value = m; }, m); await sleep(150); await ev(sub => [...document.querySelectorAll('.menu .msub-btn')].find(b => b.textContent.startsWith(sub))?.click(), sub); await page.evaluate(sub => { const b = [...document.querySelectorAll('.menu .msub-btn')].find(b => b.textContent.startsWith(sub)); b?.dispatchEvent(new MouseEvent('mouseenter')); b?.parentElement?.dispatchEvent(new MouseEvent('mouseenter')); }, sub); await sleep(200); await look(`menu ${m} ${sub}`); await esc(); }
// the set windows, layouts, arranging, peaks, scale, tracks, columns, spectrum options, choose
await page.click('.ibar .setbtn[aria-label="Set voltage"]'); await sleep(400); await look('set voltage'); await S.tap(page, 'Battery', '.setwin'); await sleep(400); await look('set battery'); await S.tap(page, 'Sequence', '.setwin'); await sleep(400); await look('set sequence'); await esc();
await page.click('.ibar .setbtn[aria-label="Current limit"]'); await sleep(400); await S.tap(page, 'Turn off', '.setwin'); await sleep(200); await look('set limit'); await esc();
await page.click('.laypick .mbtn'); await sleep(300); await look('layout list'); await esc();
await S.tap(page, 'Layout', '.menu'); await sleep(500); await look('arranging'); await S.tap(page, 'Done'); await sleep(200);
await page.click('.peakline'); await sleep(200); await look('peaks menu'); await esc();
for (const t of ['Y scale', 'Tracks']) { await S.tap(page, t, '.doctabs'); await sleep(300); await look(t); await S.tap(page, t, '.doctabs'); await esc(); }
await S.tap(page, 'Columns', '.side'); await sleep(200); await look('columns'); await S.tap(page, 'Columns', '.side'); await esc();
await S.dock(page, 'Spectrum'); await sleep(400); await S.tap(page, 'Options', '.dock'); await sleep(300); await look('spectrum options'); await esc(); await S.dock(page, 'Measure'); await sleep(500); await S.tap(page, 'Choose', '.dock'); await sleep(300); await look('measure choose'); await esc();
await S.dock(page, 'Checks'); await sleep(200); await S.tap(page, 'Add check', '.dock'); await sleep(400); await look('a check'); await S.tap(page, 'Decode', '.dock');
await S.dock(page, 'Logic'); await sleep(200); await S.tap(page, 'Decode', '.dock'); await sleep(400); await look('decode'); await ev(() => { const b = [...document.querySelectorAll('.dock .seg button')].find(x => x.textContent === 'Send'); b?.click(); }); await sleep(300); await look('send');
await ev(() => { document.querySelector('.recmore')?.click(); }); await sleep(200); await look('record menu'); await esc();
// marks, a selection, cursors, the plot menu, the readout menu
{
  await run(page, 'mark.add'); await ev(() => { __m.view.hold.value = true; __m.view.cursorMode.value = true; }); await sleep(300);
  const b = await ev(() => { const r = document.querySelector('.plot-in canvas').getBoundingClientRect(); return { x: r.x, y: r.y, w: r.width, h: r.height }; }), y = b.y + 80;
  await page.mouse.click(b.x + b.w * 0.3, y); await page.keyboard.down('Shift'); await page.mouse.click(b.x + b.w * 0.5, y); await page.keyboard.up('Shift'); await sleep(300); await look('cursors');
  await ev(() => { __m.view.cursorMode.value = false; }); await page.mouse.move(b.x + b.w * 0.45, y); await page.mouse.down(); await page.mouse.move(b.x + b.w * 0.6, y, { steps: 5 }); await page.mouse.up(); await sleep(400); await ev(() => { __m.sel.toolSel.value = 'main'; }); await sleep(300); await look('selection');
  await page.mouse.click(b.x + b.w * 0.8, y, { button: 'right' }); await sleep(300); await look('plot menu'); await esc();
  await page.mouse.click(400, 90, { button: 'right' }); await sleep(300); await look('readout menu'); await esc();
  await ev(() => { document.querySelector('.legend .lg').dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: 500, clientY: 240 })); }); await sleep(300); await look('trace menu'); await esc();
  await ev(() => { __m.sel.mainSel.value = null; __m.sel.toolSel.value = null; __m.view.hold.value = false; });
}
await cmd('view.notices'); await esc(); await cmd('view.monitor', 'monitor'); await S.tap(page, 'Edit', '.monwin'); await sleep(300); await look('monitor edit'); await run(page, 'view.monitor');
// recordings
await S.record(page, 3); await S.record(page, 3); await look('recording');
for (const t of ['Record', 'Pulses', 'Battery', 'Active/Sleep', 'Totals', 'Selections', 'Recordings']) { await S.side(page, t); await sleep(250); await look(`recording ${t}`); }
await S.tap(page, 'Overlay', '.side'); await sleep(500); await look('overlay');
await ev(() => { const t = document.querySelectorAll('.doctab')[1]; const r = t.getBoundingClientRect(); t.dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: r.x + 5, clientY: r.y + 5 })); }); await sleep(300); await look('tab menu'); await esc();
for (const id of ['file.export', 'rec.info', 'rec.down', 'rec.rename', 'ana.report', 'proj.saveas', 'edit.history']) { await cmd(id); await esc(); }
await S.live(page); await sleep(300);
// what opens in a tab
await cmd('cap.sequence', 'sequence'); await S.tap(page, 'Check', '.seqside'); await sleep(200); await look('sequence checked'); await cmd('cap.sweep', 'sweep'); await cmd('cap.boot', 'start-ups'); await S.tap(page, 'Start', '.bootbar'); await sleep(300); await look('a question'); await esc();
await S.live(page);
// readouts A and B, the panes at the edges and slid out, the rail, a fault, the link
for (const r of ['A', 'B']) { await run(page, `view.read.${r}`); await sleep(500); await look(`readouts ${r}`); await S.side(page, 'Readings'); await sleep(200); await look(`readouts ${r} readings`); } await run(page, 'view.read.C'); await sleep(300);
for (const k of ['lib', 'side', 'dock']) { await ev(k => __m.dock.place(k, 'rail'), k); await sleep(300); await look(`${k} at the edge`); await ev(k => { __m.dock.fly.value = { k, sec: k === 'lib' ? 'Output' : k === 'side' ? 'Pulses' : 'Logic' }; }, k); await sleep(400); await look(`${k} slid out`); await ev(k => { __m.dock.fly.value = null; __m.dock.place(k, 'dock'); }, k); }
await run(page, 'view.mini'); await sleep(300); await look('rail'); await run(page, 'view.mini');
await ev(() => { __m.ui.showToast('A message.', 9000); }); await sleep(200); await look('message');
await ev(() => { __m.confirm.confirmBox.value = { title: 'Question', text: 'Text', act: 'Yes', run() {} }; }).catch(() => {}); await sleep(200); await look('question'); await esc(); await ev(() => { __m.confirm.confirmBox.value = null; }).catch(() => {});
await ev(() => { __m.limits.addProfile('Test'); __m.limits.editProfile({ maxV: 1 }); }); await sleep(500); await look('above the limits'); await ev(() => { __m.limits.removeProfile(__m.limits.activeId.value); }); await esc();
await ev(() => { __m.update.updateOpen.value = true; }).catch(() => {}); await sleep(900); await look('updates'); await ev(() => { __m.update.updateOpen.value = false; }).catch(() => {}); await esc();
// windows of their own
for (const p of ['plot', 'bar', 'lib', 'side', 'dock', 'mon']) {
  const [w] = await Promise.all([new Promise(r => browser.once('targetcreated', t => r(t.page()))), ev(p => { __m.pop.openPart(p); }, p)]);
  await sleep(900); await look('main window'); if (w) await look(`window ${p}`, w); else none.push(`window ${p} did not open`);
  await ev(p => { __m.pop.closePart(p); }, p); await sleep(300);
}
await cmd('unit.disconnect', 'no unit', 900);

// ---- the key itself
const key = async (sel, wantTo) => {
  const at = await ev(sel => { const e = [...document.querySelectorAll(sel)].find(x => x.getBoundingClientRect().width > 2), r = e?.getBoundingClientRect(); return r && [r.x + r.width / 2, r.y + r.height / 2]; }, sel); if (!at) { none.push(`key: ${sel} is not there`); return; }
  await page.mouse.move(at[0] + 1, at[1]); await page.mouse.move(...at); await page.keyboard.press('F1'); await sleep(500);
  const got = await ev(async w => { const H = __paHelp, l = await H.load(), art = document.querySelector('.gd-article'); return { nav: H.nav(), want: H.resolveId(l, w), shown: art?.dataset.target ?? '' }; }, wantTo);
  const good = got.nav === got.want && got.shown === got.want; console.log(`F1 on ${sel}: ${got.shown} ${good ? 'as it should be' : `NOT ${got.want} (${wantTo})`}`); if (!good) none.push(`key: ${sel}`);
  await ev(() => __paHelp.close()); await sleep(200);
};
await key('.ibar .setbtn[aria-label="Set voltage"]', 'bar#Voltage|Set voltage'); await key('.zero-big', 'bar#Zero and calibrate|Zero current'); await key('.rauto', 'bar#Range|Auto'); await key('.status', 'status#Status bar');
await ev(() => { __m.view.settingsPage.value = 'Protection'; }); await sleep(400); await key('.dlg .srow:nth-of-type(3) .nm', 'settings#Protection|Trip delay'); await esc();
await browser.close();
// ---- a phone
{
  const p = await open({ w: 390, h: 800 }); await S.outputOn(p.page); await sleep(2500); await p.ev(() => globalThis.__paHelp.load());
  await look('phone', p.page); for (const t of ['Log', 'Battery', 'More']) { await S.tap(p.page, t, '.ph-tabs'); await sleep(300); await look(`phone ${t}`, p.page); }
  const pages = await p.ev(() => [...document.querySelectorAll('.ph-list > [data-page]')].map(b => b.dataset.page));
  for (const k of pages.filter(k => k !== 'settings' && k !== 'guide')) { await p.ev(k => document.querySelector(`.ph-list > [data-page="${k}"]`)?.click(), k); await sleep(250); await look(`phone ${k}`, p.page); await p.ev(() => document.querySelector('.ph-back')?.click()); await sleep(80); }
  await p.ev(() => document.querySelector('.ph-list > [data-page="sec:totals"]')?.click()); await sleep(200); await p.ev(() => document.querySelector('.ph-help')?.click()); await sleep(700);
  const g = await p.ev(() => document.querySelector('.gd-article')?.dataset.target ?? ''); console.log(`phone, ? on Totals: ${g}`); if (!g) none.push('phone: the ? button'); await p.browser.close();
}
if (process.argv[2]) writeFileSync(process.argv[2], [...seen.values()].join('\n') + '\n');
console.log(`${total} things on ${new Set([...seen.values()].map(x => x.split('\t')[0])).size} screens: ${none.length} without a section, ${row} to their own table row, ${total - row - coarse.length - none.length} to their section, ${coarse.length} to a chapter`);
for (const x of none) console.log(`  NONE ${x}`);
if (process.argv[2]) for (const x of coarse) console.log(`  chapter ${x}`);
const bad = errors.filter(e => !/404|Failed to load/.test(e)); if (bad.length) console.log('page errors:', bad.slice(0, 5));
process.exit(none.length || bad.length ? 1 : 0);
