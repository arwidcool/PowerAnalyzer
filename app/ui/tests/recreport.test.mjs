import { test } from 'node:test';
import assert from 'node:assert/strict';
import { esc, reportHtml, reportText, totalsOf, runText, dateText, axisOf, plotSvg, allChecks, fileName, setupText } from '../src/state/recreport.ts';
import { eng } from '../src/shell/format.ts';

const totals = { mean: 313.8e-6, peak: 0.118, coulombs: 1.255e-3, joules: 4.14e-3, samples: 1.6e6, lost: 0, skipped: 0, unmeasured: 0 };
const plot = { mn: [4e-6, 4e-6, 4e-6, 4e-6], mx: [5e-6, 0.08, 5e-6, 5e-6], gaps: [0, 0, 0, 0], log: true };
const base = { name: 'capture-1', started: '2026-12-22T04:29:21', unit: 'PowerAnalyzer Demo 0', setV: 3.3, limitA: 0.5, runS: 4, rate: '400 kSPS', note: '', from: null,
  totals, plot, checks: [{ name: 'Peak current under 100.0 mA', value: '118.0 mA', result: 'fail' }], sels: [], charge: c => eng(c, 'C'), energy: j => eng(j, 'J'), version: '0' };

test('mockup 73 texts', () => {
  assert.equal(setupText(base), 'PowerAnalyzer Demo 0, 3.3 V set, 500 mA limit, 4.000 s at 400 kSPS');
  assert.equal(dateText(base.started), '22 December 2026, 04:29');
  const h = reportHtml(base);
  for (const x of ['313.8 µA', '118.0 mA', '1.255 mC', '4.140 mJ', 'Lost samples<b>0</b>', '<td class="fail">Fail</td>', '<td class="pass">Pass</td>']) assert.ok(h.includes(x), x);
});
test('every text of the user is escaped, everywhere', () => {
  const bad = `<img src=x onerror="alert('1')">&</script>`;
  const s = { name: bad, from: bad, dur: bad, mean: bad, peak: bad, charge: bad, energy: bad };
  const h = reportHtml({ ...base, name: bad, note: bad, unit: bad, from: bad, rate: bad, checks: [{ name: bad, value: bad, result: 'unknown', why: bad }], sels: [s] });
  assert.ok(!h.includes('<img') && !h.includes('</script') && !h.includes('onerror="'));
  // only our own tags are left
  const tags = new Set([...h.matchAll(/<\/?([a-z0-9!]+)/gi)].map(m => m[1].toLowerCase()));
  for (const t of tags) assert.ok(['!doctype', 'html', 'head', 'meta', 'title', 'style', 'body', 'main', 'header', 'h1', 'span', 'p', 'svg', 'clippath', 'rect', 'line', 'text', 'path', 'div', 'b', 'table', 'tr', 'td', 'th'].includes(t), t);
  assert.equal(esc(`<>&"'`), '&lt;&gt;&amp;&quot;&#39;');
});
test('no script, no link, nothing fetched', () => {
  const h = reportHtml({ ...base, note: 'see https://x.test' });
  assert.ok(!/<script|<link|<a |<img|@import|href=|src=|url\((?!#c)/i.test(h));
});
test('totals from the engine arrays', () => {
  const t = new Float64Array(16), c = new Float64Array(10);
  // 4 s of 2 mA at 3 V: 8 mC, 24 mJ
  t[0] = 2e-3; t[2] = 5e-3; t[5] = 2e-3 * 4; t[6] = 2e-3 * 3 * 4; t[9] = 1.6e6; c[4] = 1; c[8] = 20; c[9] = 300;
  assert.deepEqual(totalsOf(t, c), { mean: 2e-3, peak: 5e-3, coulombs: 8e-3, joules: 0.024, samples: 1.6e6, lost: 1, skipped: 20, unmeasured: 300 });
  assert.ok(Number.isNaN(totalsOf(new Float64Array(16), c).mean), 'no samples is no figure, not 0');
});
test('samples skipped or not measured fail nothing and are said', () => {
  const r = { ...base, checks: [], totals: { ...totals, skipped: 7, unmeasured: 30073 } };
  assert.deepEqual(allChecks(r), [{ name: 'No lost samples', value: '0', result: 'pass' }]);
  assert.ok(reportHtml(r).includes('Skipped 7, Not measured 30,073 samples.')); assert.ok(reportText(r).includes('Not measured\t30073'));
});
test('lost samples fail and are said', () => {
  const r = { ...base, checks: [], totals: { ...totals, lost: 12 } };
  assert.deepEqual(allChecks(r), [{ name: 'No lost samples', value: '12', result: 'fail' }]);
  assert.ok(reportHtml(r).includes('left out of every figure'));
});
test('plot: spike kept, gap broken, axis', () => {
  const ax = axisOf(plot);
  assert.deepEqual(ax.ticks.map(t => eng(t, 'A', 1)), ['10 µA', '100 µA', '1 mA', '10 mA']);
  assert.ok(Math.abs(ax.pos(ax.hi) - 1) < 1e-12 && Math.abs(ax.pos(ax.lo)) < 1e-12);
  const whole = plotSvg(plot), cut = plotSvg({ ...plot, mn: [4e-6, NaN, 4e-6, 4e-6], mx: [5e-6, NaN, 5e-6, 5e-6], gaps: [0, 1, 0, 0] });
  const moves = s => s.match(/ d="([^"]*)"/)[1].split('M').length - 1;
  assert.equal(moves(whole), 1); assert.equal(moves(cut), 2);
  assert.ok(cut.includes('fill="#f6d5d2"') && !whole.includes('fill="#f6d5d2"'));
  // the spike's y: log position of 80 mA by hand
  const y = (190 - (Math.log10(0.08) - Math.log10(ax.lo)) / (Math.log10(ax.hi) - Math.log10(ax.lo)) * 190).toFixed(1);
  assert.ok(whole.includes(` ${y}`));
  assert.ok(plotSvg({ mn: [], mx: [], gaps: [], log: true }).includes('No samples'));
  assert.equal(axisOf({ mn: [NaN], mx: [NaN], gaps: [1], log: true }), null);
});
test('linear axis with negative current', () => {
  const ax = axisOf({ mn: [-1e-6, -2e-6], mx: [1e-6, 2e-6], gaps: [0, 0], log: false });
  assert.deepEqual(ax.ticks.map(t => +(t * 1e6).toFixed(3) + 0), [-2, -1, 0, 1, 2]);
});
test('run time, file name, text', () => {
  assert.deepEqual([4, 59.9999, 728, 3728].map(runText), ['4.000 s', '1 min 00 s', '12 min 08 s', '1 h 02 min 08 s']);
  assert.equal(fileName('a/b:c?'), 'a-b-c-'); assert.equal(fileName('...'), 'recording');
  assert.ok(reportText({ ...base, name: 'a\tb' }).startsWith('a b\n22 December'));
});
test('plot: only lost samples look lost', () => {
  const at = k => plotSvg({ ...plot, mn: [4e-6, k ? NaN : 4e-6, 4e-6, 4e-6], mx: [5e-6, k ? NaN : 5e-6, 5e-6, 5e-6], gaps: [0, k, 0, 0] });
  assert.ok(at(1).includes('#f6d5d2') && at(1).includes('Red: samples lost.') && !at(1).includes('Grey'));
  for (const k of [3, 4]) assert.ok(!at(k).includes('#f6d5d2') && at(k).includes('#ececec') && at(k).includes('Grey: not measured, nothing lost.') && !at(k).includes('Red'));
  assert.ok(at(2).includes('Yellow: skipped by the unit.') && !at(2).includes('Red') && !at(2).includes('#ececec'));
  const moves = s => s.match(/ d="([^"]*)"/)[1].split('M').length - 1;
  assert.deepEqual([0, 1, 2, 3].map(k => moves(at(k))), [1, 2, 2, 2]);
});
test('marks: numbered on the plot and listed, escaped', () => {
  const r = { ...base, plot: { ...plot, marks: [0.5] }, marks: [{ time: '2.000 s', text: '<b>boot' }] }, h = reportHtml(r);
  assert.ok(h.includes('<td>1</td><td>2.000 s</td><td>&lt;b&gt;boot</td>'));
  assert.ok(h.includes(`<line x1="${(56 + 0.5 * 734).toFixed(1)}"`));
  assert.ok(reportText(r).includes('Mark\tTime\tText\n1\t2.000 s\t<b>boot'));
  assert.ok(!reportHtml(base).includes('<th>Mark</th>'));
});
