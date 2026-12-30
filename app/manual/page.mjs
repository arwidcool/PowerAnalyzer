// The real app in a headless Chrome with the demo signal, for the pictures (capture.mjs) and the F1 walk (f1walk.mjs).
// Env: PA_URL = the dev server (node scripts/ui.mjs dev). PA_PUPPETEER = a folder whose node_modules has puppeteer-core. CHROME = the browser.
import { createRequire } from 'node:module';
import path from 'node:path';
import { root } from './lib.mjs';

export const URL0 = process.env.PA_URL || 'http://localhost:5340/';
export const sleep = ms => new Promise(r => setTimeout(r, ms));
export async function open({ w = 1600, h = 1000, k = 1, query = 'demo&e2e&fw=full', url = URL0 } = {}) {
  const puppeteer = createRequire(path.join(process.env.PA_PUPPETEER || root, 'package.json'))('puppeteer-core');
  const browser = await puppeteer.launch({ executablePath: process.env.CHROME ?? 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: true, protocolTimeout: 240000,
    args: ['--disable-popup-blocking', '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows', '--force-color-profile=srgb'] });
  const page = await browser.newPage(), errors = [];
  page.on('pageerror', e => errors.push(String(e))); page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
  await page.setViewport({ width: w, height: h, deviceScaleFactor: k });
  await page.goto(`${url}?${query}`, { waitUntil: 'load', timeout: 90000 });
  await page.waitForFunction(() => !!document.querySelector('.app') && !document.getElementById('splash'), { timeout: 60000 });
  // the app's own modules, the same ones it runs on
  await page.evaluate(async () => {
    const g = window.__m = {}, names = { cmd: 'shell/commands', ui: 'state/ui', view: 'state/view', cap: 'state/capture', stream: 'state/stream', unit: 'state/unit', sel: 'state/sel', arrange: 'state/arrangeStore', volt: 'state/volt', refs: 'state/refs', pop: 'state/popout', logic: 'state/logic', rec: 'state/record', trig: 'state/trigger', analysis: 'state/analysis', side: 'shell/SideTabs', gstate: 'shell/guide/state', gctx: 'shell/guide/context', gdata: 'shell/guide/data', dock: 'shell/Dock', marks: 'state/marks', keep: 'shell/keepLast', arc: 'state/arcui', limits: 'state/limits', update: 'update/state', lab: 'state/labset', checks: 'state/analysis', arr: 'shell/Arrange', seq: 'shell/Sequence', fold: 'shell/Fold', confirm: 'shell/ConfirmBox', reopen: 'state/reopen', notices: 'state/notices', boot: 'shell/BootRuns', yscale: 'state/yscale', trackh: 'state/trackh', agent: 'state/agent' };
    for (const [k, f] of Object.entries(names)) for (const x of ['.ts', '.tsx']) { try { g[k] = await import(`/src/${f}${x}`); break; } catch { /* the other ending */ } }
  });
  return { browser, page, errors, ev: (f, ...a) => page.evaluate(f, ...a) };
}
export const run = (page, id) => page.evaluate(id => window.__m.cmd.runCommand(id), id);
