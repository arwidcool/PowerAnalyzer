// What is painted, read against the axis (owner 12-29: zoomed in the wave looked bigger while the scale stayed). Every
// painted pixel of a trace must lie within the values of the samples beside it, and every axis number at its own height.
// The real plot code in a headless Chrome, a noisy trace with a few columns to a sample as a deep zoom gives.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createServer } from 'vite';

const root = fileURLToPath(new URL('..', import.meta.url));
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe', 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(existsSync);
const PAGE = `<!doctype html><meta charset="utf-8"><style>:root{--scope-bg:#000000;--rule:#000000;--muted:#00ff00;--text:#00ff00}canvas{width:900px;height:420px}</style><canvas></canvas>
<script type="module">
import { drawPlot, paneGeo, columns, L } from '/src/shell/plot.ts';
window.measure = (unit, log, every, min, max, lo, hi) => {
  const cv = document.querySelector('canvas'), n = columns(cv), mn = new Float64Array(n).fill(NaN), mx = new Float64Array(n).fill(NaN);
  // noise between lo and hi, a sample every few columns
  for (let c = 1, k = 0; c < n; c += every, k++) mn[c] = mx[c] = lo + (hi - lo) * [0, 1, 0.2, 0.9, 0.1, 0.8, 0.5][k % 7];
  const texts = [], fill = CanvasRenderingContext2D.prototype.fillText;
  CanvasRenderingContext2D.prototype.fillText = function (s, x, y, w) { texts.push([String(s), x, y]); return fill.call(this, s, x, y, w); };
  drawPlot(cv, { t0: 0, t1: 1, panes: [{ unit, log, min, max, series: [{ c: '#ff0000', cols: { mn, mx }, name: 'I' }] }] }, unit + log + every + min + max + lo);
  CanvasRenderingContext2D.prototype.fillText = fill;
  const q = paneGeo(cv)[0], img = cv.getContext('2d').getImageData(0, 0, cv.width, cv.height), first = 1, last = first + every * Math.floor((n - 1 - first) / every);
  let past = 0;
  for (let c = first + 1; c < last; c++) {
    // the samples the line in this column runs between
    let a = c - 1; while (a > first && mn[a] !== mn[a]) a--;
    let b = c + 1; while (b < last && mn[b] !== mn[b]) b++;
    let top = -Infinity, bot = Infinity; for (let i = a; i <= b; i++) if (mn[i] === mn[i]) { if (mx[i] > top) top = mx[i]; if (mn[i] < bot) bot = mn[i]; }
    for (let y = Math.ceil(q.top) + 1; y < q.top + q.ph - 1; y++) if (img.data[(y * img.width + L + c) * 4] > 90) past = Math.max(past, q.yv(top) - (y + 1), y - q.yv(bot));
  }
  // the numbers left of the plot; a narrow scale has a base and offsets from it
  const scale = { '': 1, m: 1e-3, 'µ': 1e-6, n: 1e-9 }, num = s => { const m = /^([0-9.-]+) ([mµn]?)[AVW]/.exec(s.replace('−', '-')); return m ? +m[1] * scale[m[2]] : NaN; };
  const mine = texts.filter(t => t[1] < L), base = mine.find(t => t[0].endsWith('+')), from = base ? num(base[0]) : 0;
  let label = 0, labels = 0;
  for (const t of mine) { const v = t[0] === '0' ? from : num(t[0]) + from; if (t === base || v !== v) continue; labels++; label = Math.max(label, Math.abs(q.yv(v) - t[2])); }
  return { past, label, labels };
};
window.ready = true;
</script>`;

test('a trace is painted within its values and the axis numbers stand at theirs', { skip: !CHROME && 'no Chrome or Edge', timeout: 60_000 }, async () => {
  const server = await createServer({ root, configFile: false, logLevel: 'silent', server: { port: 0, hmr: false, watch: null }, resolve: { alias: { '@': root + 'src' } }, optimizeDeps: { noDiscovery: true },
    define: { __PA_DEVICE__: 'false', __PA_VERSION__: '"test"' },
    plugins: [{ name: 'page', configureServer: s => { s.middlewares.use('/pixels.html', (_q, r) => { r.setHeader('content-type', 'text/html'); r.end(PAGE); }); } }] });
  await server.listen();
  const dir = mkdtempSync(join(tmpdir(), 'pa-pixels-'));
  const chrome = spawn(CHROME, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${dir}`, '--force-device-scale-factor=1', 'about:blank'], { windowsHide: true, stdio: ['ignore', 'ignore', 'pipe'] });
  let ws;
  try {
    const port = await new Promise((res, rej) => { let s = ''; chrome.stderr.on('data', d => { const m = /DevTools listening on ws:\/\/[^:]+:(\d+)\//.exec(s += d); if (m) res(m[1]); }); chrome.on('exit', () => rej(new Error('Chrome did not start'))); });
    let page; for (let i = 0; i < 50 && !page; i++) page = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === 'page');
    ws = new WebSocket(page.webSocketDebuggerUrl);
    await new Promise(r => ws.addEventListener('open', r));
    let id = 0; const pending = new Map();
    ws.addEventListener('message', e => { const m = JSON.parse(e.data); pending.get(m.id)?.(m.result); });
    const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
    const ev = async expression => { const r = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true }); assert.ok(!r.exceptionDetails, r.exceptionDetails?.exception?.description); return r.result.value; };
    await send('Page.navigate', { url: server.resolvedUrls.local[0] + 'pixels.html' });
    for (let i = 0; i < 200 && !(await ev('window.ready === true')); i++) await new Promise(r => setTimeout(r, 100));
    const bad = [];
    // quiet noise on a wide scale, noise over half the track, spikes over all of it; current, voltage, power; a log axis
    for (const [unit, log, min, max, lo, hi] of [['A', false, 3e-6, 6e-6, 4.1e-6, 4.3e-6], ['A', false, 0, 6e-6, 1e-6, 4e-6], ['A', false, 0, 0.1, 0.002, 0.09], ['V', false, 3.29, 3.31, 3.297, 3.303], ['W', false, 0, 3e-4, 1e-5, 2e-4], ['A', true, 1e-6, 0.3, 2e-6, 0.05]])
      for (const every of [3, 5, 12]) {
        const r = await ev(`window.measure(${JSON.stringify(unit)}, ${log}, ${every}, ${min}, ${max}, ${lo}, ${hi})`);
        if (!(r.past <= 1.5) || !(r.label <= (unit === 'V' ? 7 : 1)) || !r.labels) bad.push(`${unit}${log ? ' log' : ''} ${lo} to ${hi}, a sample every ${every} columns: ${r.past.toFixed(1)} px past its values, axis numbers ${r.label?.toFixed(1)} px off (${r.labels})`);
      }
    assert.equal(bad.length, 0, '\n' + bad.join('\n'));
  } finally {
    ws?.close(); chrome.kill(); await server.close();
    await new Promise(r => setTimeout(r, 300)); try { rmSync(dir, { recursive: true, force: true, maxRetries: 3 }); } catch { /* still held */ }
  }
});
