// Every screen of the app, one after the other, for the F1 walk (f1walk.mjs) and the pictures (capture.mjs).
// Each: [name, setup in the page, clean-up]. `m` holds the app's own modules (page.mjs).
import { run, sleep } from './page.mjs';

export const SETTINGS = ['Output', 'Protection', 'Measurement', 'Sampling', 'Display', 'Network', 'Front panel', 'Storage', 'System'];
export const DOCK = ['Pulses', 'Histogram', 'Spectrum', 'Measure', 'Math', 'Marks', 'Trigger', 'Captures', 'Checks', 'Logic', 'Log', 'Faults', 'Activity', 'Hardware', 'Console'];
export const DIALOGS = ['connect', 'calibrate', 'curcal', 'about', 'keys', 'palette', 'report', 'news', 'firmware', 'agents', 'crash', 'uisize'];
export const MENUS = ['File', 'Edit', 'View', 'Instrument', 'Capture', 'Analysis', 'Tools', 'Help'];
const close = page => page.evaluate(() => { const m = window.__m; m.ui.dialog.value = null; m.ui.openMenu.value = null; m.view.settingsPage.value = null; });
export const side = (page, t) => page.evaluate(t => { const b = [...document.querySelectorAll('[data-side]')].find(x => x.dataset.side === t || x.textContent.trim() === t); b?.click(); return !!b; }, t);
export const dock = (page, t) => page.evaluate(t => window.__m.arrange.reveal(t), t);
export async function tap(page, text, root = 'body', sel = 'button,[role=tab],[role=menuitem],.dd') {
  return page.evaluate((text, root, sel) => { const e = [...document.querySelectorAll(root)].flatMap(r => [...r.querySelectorAll(sel)]).find(b => b.textContent.trim() === text || b.title === text || b.getAttribute('aria-label') === text); e?.click(); return !!e; }, text, root, sel);
}
/** The demo as the unit comes: MID to 20 mA, zeroed with the output off (the Zero button), then 3.3 V on. */
export async function outputOn(page) {
  await page.evaluate(() => window.__m.unit.sendAll(['OUTP OFF', 'CURR:RANG:MID 0.02', 'CURR:LIM 0.5', 'VOLT 3.3'])); await sleep(4000);
  await run(page, 'unit.zero'); await sleep(2000);
  await page.waitForFunction(() => /Zero\s*Zeroed/.test(document.querySelector('.status')?.textContent ?? 'Zero Zeroed'), { timeout: 20000, polling: 500 });
  await page.evaluate(() => window.__m.unit.sendAll(['OUTP ON'])); await sleep(2500);
  // statistics and totals from now, not from the zeroing
  await page.evaluate(() => { for (const b of document.querySelectorAll('button[title="Reset average"], button[title="Reset min and max"]')) b.click(); });
  await run(page, 'edit.resetTotals');
}
/** A recording of `s` seconds, open in a tab of its own. */
export async function record(page, s = 4) {
  await page.evaluate(async s => { const r = window.__m.rec; r.recMode.value = 'timed'; r.recLength.value = s; }, s);
  await run(page, 'rec.toggle'); await sleep(s * 1000 + 2500);
}
export const live = page => page.evaluate(() => { window.__m.cap.activeTab.value = 0; });

export const SCREENS = [
  ['live', async () => {}],
  ...['Output', 'Ranges', 'Limits', 'Unit', 'Statistics', 'Trigger', 'Events', 'Pins', 'Pulses', 'Battery', 'Active/Sleep', 'Totals', 'Selections', 'Recordings'].map(t => [`side ${t}`, p => side(p, t)]),
  ...DOCK.map(t => [`dock ${t}`, p => dock(p, t)]),
  ...MENUS.map(t => [`menu ${t}`, p => p.evaluate(t => { window.__m.ui.openMenu.value = t; }, t), close]),
  ...SETTINGS.map(t => [`settings ${t}`, p => p.evaluate(t => { window.__m.view.settingsPage.value = t; }, t), close]),
  ...DIALOGS.map(t => [`dialog ${t}`, p => p.evaluate(t => window.__m.ui.openDialog(t), t), close]),
];
