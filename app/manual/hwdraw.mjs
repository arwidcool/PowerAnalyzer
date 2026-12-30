// The drawings of the hardware manuals: img/hw-*.svg. One unit is one millimetre on the page.
//   node manual/hwdraw.mjs
// hw-lines.json holds the visible edges of both cases and the main board, taken from the 3D models, in mm: x to the right, -z down.
import { readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { here, imgDir, esc } from './lib.mjs';

const LINES = JSON.parse(readFileSync(path.join(here, 'hw-lines.json'), 'utf8'));
const INK = '#1A1A1A', MUTED = '#666666', RULE = '#C9C9C9', ORANGE = '#FF6B00', OTEXT = '#BA4E00', RED = '#D32F2F', PANEL = '#F5F5F5';
const n = v => +v.toFixed(2);
const T = (x, y, s, o = {}) => `<text x="${n(x)}" y="${n(y)}" font-size="${o.size ?? 2.9}" font-weight="${o.w ?? 500}" fill="${o.fill ?? INK}" text-anchor="${o.a ?? 'start'}">${esc(s)}</text>`;
const L = (pts, o = {}) => `<path d="M${pts.map(p => p.map(n).join(' ')).join('L')}" fill="none" stroke="${o.c ?? INK}" stroke-width="${o.sw ?? .3}"${o.dash ? ` stroke-dasharray="${o.dash}"` : ''} stroke-linejoin="round" stroke-linecap="${o.cap ?? 'butt'}"/>`;
const R = (x, y, w, h, o = {}) => `<rect x="${n(x)}" y="${n(y)}" width="${n(w)}" height="${n(h)}" rx="${o.r ?? .6}" fill="${o.fill ?? 'none'}" stroke="${o.c ?? INK}" stroke-width="${o.sw ?? .3}"${o.dash ? ` stroke-dasharray="${o.dash}"` : ''}/>`;
const C = (x, y, r, o = {}) => `<circle cx="${n(x)}" cy="${n(y)}" r="${r}" fill="${o.fill ?? 'none'}" stroke="${o.c ?? INK}" stroke-width="${o.sw ?? .3}"/>`;
const head = (x, y, a, s = 1.7, c = INK) => { const p = (d, k) => [x - k * Math.cos(a + d), y - k * Math.sin(a + d)]; return `<path d="M${n(x)} ${n(y)}L${p(.32, s).map(n).join(' ')}L${p(-.32, s).map(n).join(' ')}Z" fill="${c}"/>`; };
const arrow = (pts, o = {}) => { const [a, b] = pts.slice(-2); return L(pts, o) + head(...b, Math.atan2(b[1] - a[1], b[0] - a[0]), o.s ?? 1.9, o.c ?? INK); };
/** A numbered callout: the number, then a line to a dot on the part. */
const pin = (k, x, y, ...to) => L([[x, y], ...to], { c: OTEXT, sw: .28 }) + C(...to.at(-1), .55, { fill: OTEXT, c: 'none', sw: 0 }) + C(x, y, 2.5, { fill: ORANGE, sw: .35 }) + T(x, y + 1.05, String(k), { size: 3, w: 800, a: 'middle' });
const dim = (x1, y1, x2, y2, s, o = {}) => { const v = x1 === x2, a = v ? Math.PI / 2 : 0, m = [(x1 + x2) / 2, (y1 + y2) / 2]; return L([[x1, y1], [x2, y2]], { sw: .2 }) + head(x2, y2, a) + head(x1, y1, a + Math.PI) + (v ? `<g transform="translate(${n(m[0] - 1)} ${n(m[1])}) rotate(-90)">${T(0, 0, s, { a: 'middle', size: 2.8, w: 600 })}</g>` : T(m[0], m[1] - 1, s, { a: 'middle', size: 2.8, w: 600 })) + (o.ext ?? []).map(e => L(e, { sw: .15, c: MUTED })).join(''); };
const save = (name, w, h, body) => writeFileSync(path.join(imgDir, name + '.svg'), `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${w} ${h}">${body}</svg>\n`);

const STROKE = { case: [INK, .26], keys: ['#444444', .22], knob: ['#444444', .2], ports: ['#333333', .2], hw: [INK, .22], mark: [ORANGE, .24], psu: ['#444444', .2], inlet: [INK, .24] };
/** One view of a case. ox, oy: where x = 0 and z = 0 come to lie. */
const view = (which, v, ox, oy, s, o = {}) => `<g transform="translate(${n(ox)} ${n(oy)}) scale(${s})"${o.clip ? ` clip-path="url(#${o.clip})"` : ''}>` + Object.entries(LINES[which][v]).filter(([k, p]) => p && !(o.skip ?? []).includes(k)).map(([k, p]) => `<path d="${p}" fill="none" stroke="${STROKE[k][0]}" stroke-width="${n(STROKE[k][1] / s)}" stroke-linejoin="round"/>`).join('') + '</g>';
const KEYS = [['7', 9, 78.1], ['8', 26, 78.1], ['9', 43, 78.1], ['4', 9, 63.6], ['5', 26, 63.6], ['6', 43, 63.6], ['1', 9, 49.1], ['2', 26, 49.1], ['3', 43, 49.1], ['.', 9, 34.6], ['0', 26, 34.6], ['DEL', 43, 34.6, 3.4], ['ENTER', 24, 22.6, 3.6], ['OUTPUT', 63.2, 26.4, 3.6]];
const front = (ox, oy, s) => R(ox + 2.6 * s, oy - 152.7 * s, 73.5 * s, 49 * s, { fill: '#0D0D0D', sw: 0, c: 'none' }) + `<image href="img/panel-home.png" x="${n(ox + 2.6 * s)}" y="${n(oy - 152.7 * s)}" width="${n(73.5 * s)}" height="${n(49 * s)}"/>` + view('full', 'front', ox, oy, s) + KEYS.map(([t, x, z, k = 4.6]) => T(ox + x * s, oy - (z - k * .36) * s, t, { size: n(k * s), w: 600, a: 'middle', fill: '#333333' })).join('');

{ // the front of the full instrument
  const s = .8, ox = 24, oy = 136, X = x => ox + x * s, Z = z => oy - z * s, l = 6, r = 122;
  save('hw-front-full', 128, 166, front(ox, oy, s)
    + pin(1, l, Z(140), [X(2.6), Z(140)]) + pin(2, l, Z(93.6), [X(7), Z(93.6)]) + pin(4, l, Z(63.6), [X(4), Z(63.6)]) + pin(5, l, Z(22.6), [X(4.5), Z(22.6)])
    + pin(3, r, Z(130), [X(97), Z(130)]) + pin(6, r, Z(62), [X(90), Z(62)]) + pin(7, r, Z(44), [X(70), Z(44)], [X(70), Z(35)]) + pin(8, r, Z(28.5), [X(96), Z(28.5)])
    + pin(9, X(3), 160, [X(3), Z(4)]) + pin(10, X(17), 160, [X(17), Z(3)]) + pin(11, X(30), 160, [X(27), Z(4)]) + pin(12, X(44), 160, [X(40.5), Z(5)]) + pin(13, X(63), 160, [X(59.5), Z(5)]));
}
{ // left side and back of the full instrument
  const s = .52, ox = 78, oy = 92, X = y => ox - y * s, Z = z => oy - z * s;
  save('hw-side-full', 156, 112, view('full', 'left', ox, oy, s)
    + pin(1, X(-41), 107, [X(-50.5), Z(6)]) + pin(2, X(-22), 107, [X(-31.2), Z(6)]) + pin(3, X(-2), 107, [X(-13), Z(3.2)]) + pin(4, X(122), 107, [X(88), Z(-10)]) + pin(5, 5, 24, [X(120), Z(141.5)]));
  const k = .62, bx = 88, by = 108, BX = x => bx - x * k, BZ = z => by - z * k;
  save('hw-back-full', 128, 126, view('full', 'back', bx, by, k)
    + pin(1, 120, BZ(105), [BX(22), BZ(105)]) + pin(2, 6, BZ(36), [BX(80), BZ(33)]) + pin(3, 6, BZ(18.4), [BX(84), BZ(18.4)]) + pin(4, 6, BZ(1), [BX(82), BZ(4.7)]) + pin(5, 120, BZ(158), [BX(12.5), BZ(158.4)]));
}
{ // front and left side of the standalone
  const s = 1.18, ox = 20, oy = 40, X = x => ox + x * s, Z = z => oy - z * s;
  save('hw-front-solo', 160, 72, view('standalone', 'front', ox, oy, s)
    + pin(1, X(3), 66, [X(3), Z(5)]) + pin(2, X(17), 66, [X(17), Z(2)]) + pin(3, X(28), 66, [X(27), Z(5)]) + pin(4, X(44), 66, [X(40.5), Z(7)]) + pin(5, X(63), 66, [X(59.5), Z(7)]) + pin(6, X(97), 66, [X(92), Z(8.2)]));
  save('hw-side-solo', 160, 72, view('standalone', 'left', 22, oy, s)
    + pin(1, 22 + 58 * s, 66, [22 + 50.5 * s, Z(7)]) + pin(2, 22 + 36 * s, 66, [22 + 31.2 * s, Z(7)]) + pin(3, 22 + 14 * s, 66, [22 + 13 * s, Z(3.2)]));
}
{ // the front connectors, contact by contact: the same main board in both cases
  const s = 2.5, ox = 8, oy = 58, X = x => ox + x * s, Z = z => oy - z * s;
  const f = LINES.full.front.ports, up = ['D7', 'D1', 'D3', 'D5', 'VCC_EXT'], lo = ['D6', 'D0', 'D2', 'D4', 'GND'];
  let b = `<g transform="translate(${ox} ${oy}) scale(${s})"><path d="${f}" fill="none" stroke="#333333" stroke-width=".1"/></g>`;
  b += up.map((t, i) => { const x = X(11.71 + i * 2.54); return L([[x, Z(5.3)], [x, i === 4 ? 21 : 33 - (i % 2) * 4]], { sw: .22, c: OTEXT }) + T(x, i === 4 ? 20 : 32 - (i % 2) * 4, t, { size: 2.7, w: 600, a: 'middle' }); }).join('');
  b += lo.map((t, i) => { const x = X(11.71 + i * 2.54); return L([[x, Z(2.8)], [x, 65 + (i % 2) * 4]], { sw: .22, c: OTEXT }) + T(x, 68 + (i % 2) * 4, t, { size: 2.7, w: 600, a: 'middle' }); }).join('');
  const term = (x1, x2, a, c, name) => [[x1, a, -1], [x2, c, 1]].map(([x, t, d]) => L([[X(x), Z(7)], [X(x), 65]], { sw: .22, c: OTEXT }) + T(X(x) + d * .4, 68, t, { size: 2.7, w: 600, a: d < 0 ? 'end' : 'start' })).join('') + T(X((x1 + x2) / 2), 14, name, { size: 3.1, w: 700, a: 'middle' });
  b += term(1.78, 4.32, 'Ground', '', 'Trigger') + T(X(4.32) - .6, 72, 'Signal', { size: 2.7, w: 600, a: 'middle' }) + L([[X(4.32), 65], [X(4.32), 69.4]], { sw: .22, c: OTEXT });
  b += term(25.91, 28.45, '', '', 'Sense') + T(X(25.91), 68, '−', { size: 3.4, w: 700, a: 'middle' }) + T(X(28.45), 68, '+', { size: 3.4, w: 700, a: 'middle' });
  b += T(X(17), 14, 'Logic port', { size: 3.1, w: 700, a: 'middle' }) + T(X(40.5), 14, 'Output minus', { size: 3.1, w: 700, a: 'middle' }) + T(X(59.5), 14, 'Output plus', { size: 3.1, w: 700, a: 'middle', fill: RED });
  b += T(X(40.5), 68, 'Black', { size: 2.7, w: 600, a: 'middle' }) + T(X(59.5), 68, 'Red', { size: 2.7, w: 600, a: 'middle' });
  save('hw-contacts', 174, 76, b);
}
const heat = v => 5 / (4.79 - v);
{ // the operating area
  const W = 150, H = 92, X = v => 16 + v * 8.4, Y = a => 78 - a * 21, pts = []; for (let v = 0; v <= 2.13; v += .1) pts.push([v, heat(v)]); pts.push([2.13, 1.88], [2.5, 2.2], [3, 2.62], [3.55, 3]);
  const cur = pts.map(([v, a]) => [X(v), Y(a)]);
  let b = `<path d="M${[[X(0), Y(0)], ...cur, [X(15), Y(3)], [X(15), Y(0)]].map(p => p.map(n).join(' ')).join('L')}Z" fill="#FFE9DA"/>`;
  b += `<path d="M${[...cur, [X(0), Y(3)]].map(p => p.map(n).join(' ')).join('L')}Z" fill="#E6E6E6"/>`;
  for (let v = 0; v <= 15; v++) b += L([[X(v), Y(0)], [X(v), Y(3)]], { sw: .12, c: RULE }) + (v % 3 && v !== 15 ? '' : T(X(v), 82.5, String(v), { size: 2.8, a: 'middle' }));
  for (let a = 0; a <= 3; a += .5) b += L([[X(0), Y(a)], [X(15), Y(a)]], { sw: .12, c: RULE }) + T(14, Y(a) + 1, a.toFixed(1), { size: 2.8, a: 'end' });
  b += L([[X(0), Y(3)], [X(0), Y(0)], [X(15), Y(0)]], { sw: .35 }) + L([...cur, [X(15), Y(3)], [X(15), Y(0)]], { c: ORANGE, sw: .8 }) + L([cur[0], [X(0), Y(0)]], { c: ORANGE, sw: .8 });
  for (const [v, a] of [[.93, 1.3], [1.5, 1.52], [2.13, 1.88], [3.55, 3]]) b += C(X(v), Y(a), .8, { fill: '#fff', c: OTEXT, sw: .4 });
  b += T(X(9), Y(1.8), '3 A from 0 to 15 V set range', { size: 4, w: 700, a: 'middle' }) + T(X(9), Y(1.6), 'One quadrant: the unit sources only', { size: 2.9, a: 'middle', fill: MUTED });
  b += L([[X(1.1), Y(2.4)], [X(1.1), 9.5], [X(2), 9.5]], { sw: .25, c: MUTED }) + T(X(2.15), 8.2, 'Heat limit of the output stage', { size: 2.9, w: 700 }) + T(X(2.15), 11.8, 'Lowers the current at very low voltages only', { size: 2.7, fill: MUTED });
  b += T(X(7.5), 88, 'Output voltage, V', { size: 2.9, w: 600, a: 'middle' }) + `<g transform="translate(4 ${Y(1.5)}) rotate(-90)">${T(0, 0, 'Output current, A', { size: 2.9, w: 600, a: 'middle' })}</g>`;
  save('hw-area', W, H, b);
}
{ // what happens at the current limit
  const P = [['Hold current', 0], ['Fold back', 1], ['Turn off', 2]], W = 172, pw = 50; let b = '';
  P.forEach(([name, k], i) => {
    const x = 8 + i * 56, v0 = 34, i0 = 62, on = x + 13, end = x + pw;
    b += T(x, 5, name, { size: 3.3, w: 700 }) + L([[x, 12], [x, v0], [end, v0]], { sw: .25 }) + L([[x, 40], [x, i0], [end, i0]], { sw: .25 }) + T(x - 1.2, 15, 'V', { size: 2.7, a: 'end', fill: MUTED }) + T(x - 1.2, 43, 'I', { size: 2.7, a: 'end', fill: MUTED });
    b += L([[x, 48], [end, 48]], { sw: .2, dash: '1 .8', c: MUTED }) + (i ? '' : T(end, 47, 'Set limit', { size: 2.5, a: 'end', fill: MUTED })) + L([[on, 9], [on, i0]], { sw: .2, dash: '.6 .8', c: OTEXT }) + T(on, 69, 'Overload starts', { size: 2.5, a: 'middle', fill: OTEXT });
    if (k === 0) b += L([[x, 16], [on, 16], [on + 2, 30], [end, 30]], { c: INK, sw: .6 }) + L([[x, 57], [on, 57], [on + .6, 48], [end, 48]], { c: ORANGE, sw: .7 });
    if (k === 1) b += L([[x, 16], [on, 16], [on + 2, 32.6], [on + 14, 32.6], [on + 14.6, 31], [on + 16.4, 31], [on + 17, 32.6], [on + 29, 32.6], [on + 29.6, 31], [on + 31.4, 31], [on + 32, 32.6], [end, 32.6]], { c: INK, sw: .6 }) + L([[x, 57], [on, 57], [on + .6, 48], [on + 3, 48], [on + 3.6, 60], [on + 14, 60], [on + 14.6, 48], [on + 16.4, 48], [on + 17, 60], [on + 29, 60], [on + 29.6, 48], [on + 31.4, 48], [on + 32, 60], [end, 60]], { c: ORANGE, sw: .7 }) + T(on + 8.5, 58.6, '100 mA', { size: 2.5, a: 'middle' }) + T(on + 23, 44.6, 'A try each second', { size: 2.5, a: 'middle' });
    if (k === 2) b += L([[x, 16], [on, 16], [on + 2, 30], [on + 16, 30], [on + 17, v0], [end, v0]], { c: INK, sw: .6 }) + L([[x, 57], [on, 57], [on + .6, 48], [on + 16, 48], [on + 16.5, i0], [end, i0]], { c: ORANGE, sw: .7 }) + arrow([[on + 6, 44], [on + 16, 44]], { sw: .25, s: 1.5 }) + arrow([[on + 10, 44], [on, 44]], { sw: .25, s: 1.5 }) + T(on + 17.5, 45, '1 ms to 10 s', { size: 2.5 });
  });
  save('hw-limit', W, 72, b);
}
const post = (x, y, plus) => C(x, y, 3, { sw: .5, c: plus ? RED : INK }) + C(x, y, 1.6, { fill: plus ? RED : INK, c: 'none', sw: 0 }) + T(x - 4.6, y + 1.1, plus ? '+' : '−', { size: 3.6, w: 800, a: 'middle', fill: plus ? RED : INK });
const box = (x, y, w, h, t, sub, o = {}) => R(x, y, w, h, { fill: o.fill ?? PANEL, sw: .35, c: o.c }) + T(x + w / 2, y + h / 2 + (sub ? -.4 : 1.05), t, { size: o.size ?? 3, w: 700, a: 'middle' }) + (sub ? [].concat(sub).map((q, i) => T(x + w / 2, y + h / 2 + 3 + i * 3.2, q, { size: 2.5, a: 'middle', fill: MUTED })).join('') : '');
{ // two wires, four wires
  const unit = (y, sense) => R(4, y, 40, 44, { fill: PANEL, sw: .4 }) + T(8, y + 6, 'PowerAnalyzer', { size: 3.1, w: 700 }) + (sense ? T(8, y + 14, 'Sense +', { size: 2.7 }) + T(8, y + 40, 'Sense −', { size: 2.7 }) + C(40, y + 13, 1.1, { fill: '#fff' }) + C(40, y + 39, 1.1, { fill: '#fff' }) : '') + post(38, y + 21, true) + post(38, y + 31, false);
  const dut = y => R(124, y + 12, 34, 28, { fill: '#fff', sw: .4 }) + T(143, y + 27.2, 'Your device', { size: 3.1, w: 700, a: 'middle' }) + C(124, y + 21, .9, { fill: RED, c: RED }) + C(124, y + 31, .9, { fill: INK });
  const lead = (x, y, c) => R(x - 7, y - 1.7, 14, 3.4, { fill: '#fff', c, sw: .4, r: .3 });
  save('hw-two-wire', 164, 50, unit(3) + L([[41, 24], [124, 24]], { c: RED, sw: .8 }) + L([[41, 34], [124, 34]], { sw: .8 }) + lead(82, 24, RED) + lead(82, 34, INK) + T(82, 19.6, 'Resistance of the plus lead', { size: 2.6, a: 'middle', fill: MUTED }) + T(82, 40.4, 'Resistance of the minus lead', { size: 2.6, a: 'middle', fill: MUTED }) + dut(3));
  save('hw-four-wire', 164, 50, unit(3, true) + L([[41, 24], [124, 24]], { c: RED, sw: .8 }) + L([[41, 34], [124, 34]], { sw: .8 }) + lead(82, 24, RED) + lead(82, 34, INK) + L([[41, 16], [118, 16], [124, 24]], { c: RED, sw: .35 }) + L([[41, 42], [118, 42], [124, 34]], { sw: .35 }) + T(82, 14, 'Thin wire, no load current in it', { size: 2.6, a: 'middle', fill: MUTED }) + T(82, 46.4, 'Join each pair at the device itself', { size: 2.6, a: 'middle', fill: MUTED }) + dut(3));
}
{ // set-ups of the performance check
  const u = (x, y) => R(x, y, 34, 34, { fill: PANEL, sw: .4 }) + T(x + 4, y + 6, 'PowerAnalyzer', { size: 2.9, w: 700 }) + post(x + 28, y + 14, true) + post(x + 28, y + 26, false), m = (x, y, s) => C(x, y, 5.4, { fill: '#fff', sw: .45 }) + T(x, y + 1.4, s, { size: 4, w: 700, a: 'middle' });
  let b = T(4, 5, 'A. Voltage', { size: 3.2, w: 700 }) + u(4, 9) + L([[35, 23], [58, 23], [58, 24.5]], { c: RED, sw: .6 }) + L([[35, 35], [58, 35], [58, 34]], { sw: .6 }) + m(58, 29, 'V') + T(66, 30, 'Multimeter', { size: 2.7, fill: MUTED });
  b += T(88, 5, 'B. Current', { size: 3.2, w: 700 }) + u(88, 9) + L([[119, 23], [134, 23]], { c: RED, sw: .6 }) + m(139.5, 23, 'A') + L([[145, 23], [160, 23], [160, 25]], { c: RED, sw: .6 }) + R(157, 25, 6, 9, { fill: '#fff', sw: .45, r: .3 }) + L([[160, 34], [160, 38], [126, 38], [126, 35], [119, 35]], { sw: .6 }) + T(155.5, 30.4, 'Load', { size: 2.7, a: 'end', fill: MUTED }) + T(139.5, 15.4, 'Multimeter in series', { size: 2.7, a: 'middle', fill: MUTED });
  save('hw-check', 168, 46, b);
}
{ // how it works
  const y1 = 8, h = 16, y2 = 40, y3 = 74, y4 = 108; let b = '';
  const block = full => {
    let q = box(2, y1, 27, h, 'USB-C PD', '20 or 21 V, 3 A') + (full ? box(2, y1 + 20, 27, h, 'Mains module', '24 V DC, 4 A', { size: 2.8 }) + box(2, y1 + 44, 27, h, 'Mains inlet', 'fuse, switch') + arrow([[15.5, y1 + 44], [15.5, y1 + 36]]) : '');
    q += box(37, y1, 27, h, 'Fuse, surge clamp', 'inrush control', { size: 2.7 }) + box(72, y1, 27, h, 'Pre-regulator', 'follows the output') + box(107, y1, 27, h, 'Linear stage', 'sets the output') + box(142, y1, 28, h, 'Three shunts', 'Low, Mid, High');
    q += arrow([[29, y1 + 8], [37, y1 + 8]]) + arrow([[64, y1 + 8], [72, y1 + 8]]) + arrow([[99, y1 + 8], [107, y1 + 8]]) + arrow([[134, y1 + 8], [142, y1 + 8]]);
    if (full) q += arrow([[29, y1 + 28], [44, y1 + 28], [44, y1 + 16]]) + T(47, y1 + 22, 'The higher voltage', { size: 2.5, fill: MUTED }) + T(47, y1 + 25.4, 'is used', { size: 2.5, fill: MUTED });
    q += box(142, y2, 28, h, 'Output relay', 'and discharge') + arrow([[156, y1 + h], [156, y2]]) + box(142, y3, 28, h, 'Output posts', 'and sense', { fill: '#FFE9DA', c: ORANGE }) + arrow([[156, y2 + h], [156, y3]]);
    q += box(107, y2, 27, h, 'Control loops', 'voltage, current') + arrow([[120.5, y2], [120.5, y1 + h]]) + arrow([[142, y3 + 5], [136, y3 + 5], [136, y2 + 9], [134, y2 + 9]], { dash: '1.4 .9' }) ;
    q += box(72, y2, 27, h, 'Converters', 'set voltage, limit') + arrow([[99, y2 + 8], [107, y2 + 8]]) + box(107, y3, 27, h, '16-bit converter', '1,000,000 a second', { size: 2.7 }) + arrow([[166, y1 + h], [166, y1 + h + 4], [172.5, y1 + h + 4], [172.5, y3 + 22], [120.5, y3 + 22], [120.5, y3 + h]], { dash: '1.4 .9' }) + T(146, y3 + 21, 'current and voltage', { size: 2.5, fill: MUTED, a: 'middle' });
    q += box(72, y3, 27, h, 'Main processor', '2 cores, watchdog', { size: 2.8 }) + arrow([[107, y3 + 8], [99, y3 + 8]]) + arrow([[85.5, y3], [85.5, y2 + h]]) + box(37, y3, 27, h, 'USB-B, Ethernet', 'to the computer', { size: 2.7 }) + arrow([[72, y3 + 8], [64, y3 + 8]]) + arrow([[66, y3 + 8], [72, y3 + 8]]);
    q += full ? box(37, y4, 27, h, 'Trigger, logic', 'timed with samples', { size: 2.8 }) + arrow([[64, y4 + 8], [68, y4 + 8], [68, y3 + 12.5], [72, y3 + 12.5]]) : box(72, y4, 27, h, 'Trigger, logic', 'timed with samples', { size: 2.8 }) + arrow([[85.5, y4], [85.5, y3 + h]]);
    if (full) q += box(72, y4, 27, h, 'Panel processor', 'keys, knob, lights', { size: 2.7 }) + arrow([[82, y3 + h], [82, y4]]) + arrow([[82, y4 - 3], [82, y3 + h]]) + box(107, y4, 27, h, 'Display', '3.5 inch') + arrow([[92, y3 + h], [92, y3 + 27], [113, y3 + 27], [113, y4]]);
    return q;
  };
  save('hw-block-full', 175, 128, block(true)); save('hw-block-solo', 175, 128, block(false)); void b;
}
{ // dimensions
  const s = .4, W = 107, D = 243, Hh = 179;
  { const ox = 20, oy = 80, bx = x => ox + x * s, bz = z => oy - z * s, sx = 166; // front, left side
    let b = front(ox, oy, s) + view('full', 'left', sx - 104.4 * s, oy, s);
    const y = v => sx - 104.4 * s - v * s, lo = bz(-14.4), hi = bz(164.7);
    b += dim(bx(-3.4), 9, bx(103.4), 9, String(W), { ext: [[[bx(-3.4), 7.5], [bx(-3.4), hi - 1]], [[bx(103.4), 7.5], [bx(103.4), hi - 1]]] });
    b += dim(12, hi, 12, lo, String(Hh), { ext: [[[10.5, hi], [bx(-3.4) - 1, hi]], [[10.5, lo], [bx(-3.4) - 1, lo]]] });
    b += dim(y(138.7), 9, y(-104.4), 9, String(D), { ext: [[[y(138.7), 7.5], [y(138.7), hi - 1]], [[y(-104.4), 7.5], [y(-104.4), hi - 1]]] });
    b += L([[y(-120.9), bz(44) + 1], [y(-120.9), 101]], { sw: .15, c: MUTED }) + L([[y(-104.4), lo + 1], [y(-104.4), 101]], { sw: .15, c: MUTED }) + arrow([[y(-104.4) - 8, 99], [y(-104.4), 99]], { sw: .2, s: 1.7 }) + arrow([[y(-120.9) + 8, 99], [y(-120.9), 99]], { sw: .2, s: 1.7 }) + T(y(-104.4) - 9, 100, '16.5 knob', { size: 2.8, w: 600, a: 'end' });
    b += T(bx(50), 94, 'Front', { size: 2.9, w: 700, a: 'middle' }) + T(y(17), 94, 'Left side', { size: 2.9, w: 700, a: 'middle' });
    save('hw-dim-full', 174, 104, b); }
  { const k = .62, ox = 24, oy = 34, X = x => ox + x * k, Z = z => oy - z * k, hi = Z(28.7), lo = Z(-12.4), lx = 166 - 108.2 * k, Y = v => lx - v * k;
    let b = view('standalone', 'front', ox, oy, k) + view('standalone', 'left', lx, oy, k);
    b += dim(X(-6.2), 9, X(106.2), 9, '112', { ext: [[[X(-6.2), 7.5], [X(-6.2), hi + 3]], [[X(106.2), 7.5], [X(106.2), hi + 3]]] }) + dim(12, hi, 12, lo, '41', { ext: [[[10.5, hi], [X(10), hi]], [[10.5, lo], [X(-4), lo]]] });
    b += dim(Y(7.2), 9, Y(-108.2), 9, '115', { ext: [[[Y(7.2), 7.5], [Y(7.2), hi + 3]], [[Y(-108.2), 7.5], [Y(-108.2), hi + 3]]] });
    b += L([[Y(-116.3), Z(2) + 1], [Y(-116.3), 53]], { sw: .15, c: MUTED }) + L([[Y(-108.2), lo + 1], [Y(-108.2), 53]], { sw: .15, c: MUTED }) + arrow([[Y(-108.2) - 7, 51], [Y(-108.2), 51]], { sw: .2, s: 1.7 }) + arrow([[Y(-116.3) + 5, 51], [Y(-116.3), 51]], { sw: .2, s: 1.7 }) + T(Y(-108.2) - 8, 52, '8 posts', { size: 2.8, w: 600, a: 'end' });
    b += T(X(50), 48, 'Front', { size: 2.9, w: 700, a: 'middle' }) + T(Y(-50), 48, 'Left side', { size: 2.9, w: 700, a: 'middle' });
    save('hw-dim-solo', 174, 56, b); }
}
{ // the main board
  const s = 1.02, ox = 30, oy = 11, X = x => ox + x * s, Y = y => oy - y * s, px = 100 * s / 1147 * 1500; // the render: 1500 px, the board from 208, 87
  save('hw-board', 164, 122, `<clipPath id="bd"><rect x="20" y="2" width="124" height="118" rx=".6"/></clipPath><rect x="20" y="2" width="124" height="118" rx=".6" fill="#0D0D0D"/><image clip-path="url(#bd)" href="img/board-main-top.png" x="${n(X(0) - 208 / 1500 * px)}" y="${n(Y(0) - 87 / 1500 * px)}" width="${n(px)}" height="${n(px)}"/>`
    + pin(1, 5, 14, [X(12.2), Y(-6)]) + pin(2, 5, 27, [X(29.7), Y(-15.3)]) + pin(3, 5, 44, [X(29.6), Y(-32.9)]) + pin(4, 5, 84, [X(11.8), Y(-69)]) + pin(5, 5, 94, [X(5.9), Y(-78)])
    + pin(6, 159, 20, [X(40), Y(-8)]) + pin(7, 159, 47, [X(39.9), Y(-34.6)]) + pin(8, 159, 58, [X(93), Y(-41.2)]) + pin(9, 159, 80, [X(25), Y(-77.6)]) + pin(10, 159, 101, [X(85), Y(-91)]) + pin(11, 159, 34, [X(32.2), Y(-26.4)]) );
}
{ // the open unit from above
  const s = .6, ox = 34, oy = 92, X = x => ox + x * s, Y = y => oy - y * s, r = 118;
  save('hw-inside', 124, 172, view('full', 'inside', ox, oy, s)
    + pin(1, r, Y(112), [X(76), Y(112)]) + pin(2, 6, Y(98), [X(52), Y(111)]) + pin(3, 6, Y(66), [X(20), Y(66)]) + pin(4, 6, Y(32), [X(29), Y(32)])
    + pin(5, 6, Y(-8), [X(14), Y(-10)]) + pin(6, r, Y(-50), [X(60), Y(-50)]) + pin(7, r, Y(-95), [X(96), Y(-95)]));
}
{ // the 24 V terminal, from the render of the main board
  const k = 2.1, x0 = 34, y0 = 12, X = x => x0 + x * k, Y = y => y0 - y * k, u = k / 11.47;
  save('hw-dc', 124, 74, `<clipPath id="dc"><rect x="14" y="2" width="96" height="62" rx=".6"/></clipPath><rect x="14" y="2" width="96" height="62" rx=".6" fill="#0D0D0D"/><image clip-path="url(#dc)" href="img/board-main-top.png" x="${n(X(0) - 208 * u)}" y="${n(Y(0) - 87 * u)}" width="${n(1500 * u)}" height="${n(1500 * u)}"/>`
    + [[12.2, OTEXT], [20.4, OTEXT]].map(([x, c]) => L([[X(x), Y(-9)], [X(x), 68]], { sw: .3, c }) + C(X(x), Y(-9), .6, { fill: c, c: 'none' })).join('')
    + T(X(12.2) - .8, 72, 'Minus', { size: 3, w: 700, a: 'end' }) + T(X(20.4) + .8, 72, 'Plus, 24 V', { size: 3, w: 700, fill: RED }));
}

// ---- things beside the unit: cables, plugs, a board. Each is drawn at its place, x and y are its connecting end.
const P = (d, o = {}) => `<path d="${d}" fill="${o.fill ?? 'none'}" stroke="${o.c ?? INK}" stroke-width="${o.sw ?? .3}" stroke-linejoin="round" stroke-linecap="${o.cap ?? 'round'}"${o.dash ? ` stroke-dasharray="${o.dash}"` : ''}/>`;
/** A cable: a thick line with a light core. */
const cable = (d, o = {}) => P(d, { sw: o.w ?? 2, c: o.c ?? INK }) + P(d, { sw: (o.w ?? 2) - .6, c: o.core ?? '#FFFFFF' });
const G = (x, y, k, body, r = 0) => `<g transform="translate(${n(x)} ${n(y)})${r ? ` rotate(${r})` : ''} scale(${k})">${body}</g>`;
/** Plugs pointing up: the tip at 0, 0. */
const usbc = R(-4.1, 0, 8.2, 6.5, { fill: '#E6E6E6', r: 1.2 }) + R(-6, 6.5, 12, 17, { fill: '#fff', r: 1.6 }) + R(-1.8, 23.5, 3.6, 5, { fill: '#fff', r: .6 });
const usbb = P('M-5.6 0H5.6V9H-5.6Z', { fill: '#CFE2FF' }) + L([[-3.6, 2.2], [3.6, 2.2]], { sw: .25 }) + R(-7.4, 9, 14.8, 18, { fill: '#fff', r: 1.4 }) + R(-2.2, 27, 4.4, 5, { fill: '#fff', r: .6 });
const rj45 = P('M-5.8 0H5.8V13H-5.8Z', { fill: '#fff' }) + [-4.2, -3, -1.8, -.6, .6, 1.8, 3, 4.2].map(x => L([[x, .8], [x, 4.4]], { sw: .35, c: '#B8860B' })).join('') + P('M-1.8 13V6.4H1.8V13', { fill: '#E6E6E6' }) + P('M-4.8 13H4.8L4 21H-4Z', { fill: '#fff' }) + [15, 17, 19].map(y => L([[-3.4, y], [3.4, y]], { sw: .2 })).join('');
const usba = R(-6, 0, 12, 12, { fill: '#E6E6E6', r: .4 }) + R(-4, 3, 2.4, 2.4, { fill: '#fff', r: .2 }) + R(1.6, 3, 2.4, 2.4, { fill: '#fff', r: .2 }) + R(-7.4, 12, 14.8, 17, { fill: '#fff', r: 1.4 }) + R(-2.2, 29, 4.4, 5, { fill: '#fff', r: .6 });
const banana = c => P('M-1.4 14V2.4Q-1.4 0 0 0Q1.4 0 1.4 2.4V14Z', { fill: '#F0E2B6' }) + L([[0, 3], [0, 12]], { sw: .25 }) + P('M-3.2 14H3.2L2.6 34H-2.6Z', { fill: c, c: INK }) + [18, 21, 24, 27].map(y => L([[-2.6, y], [2.6, y]], { sw: .25, c: '#fff' })).join('');
const c13 = P('M-8 0H8V11L5 17H-5L-8 11Z', { fill: '#fff' }) + [-4.5, 0, 4.5].map(x => R(x - .7, 2, 1.4, 4.6, { fill: INK, r: .1, sw: .1 })).join('') + R(-2.4, 17, 4.8, 6, { fill: '#fff', r: .6 });
const charger = (w = 24, h = 26) => R(-w / 2, 0, w, h, { fill: '#fff', sw: .4, r: 2.4 }) + R(-3.6, h - 4.6, 7.2, 2.2, { fill: '#E6E6E6', r: 1.1 }) + T(0, 9, 'USB-C PD', { size: 2.9, w: 700, a: 'middle' }) + T(0, 13.2, '20 V, 3 A', { size: 2.7, a: 'middle', fill: MUTED }) + [-5, 5].map(x => R(x - .8, -6, 1.6, 6, { fill: '#E6E6E6', r: .3 })).join('');
const laptop = (x, y, t) => R(x, y, 34, 22, { fill: '#fff', sw: .4, r: 1.2 }) + R(x + 2, y + 2, 30, 18, { fill: '#0D0D0D', r: .4, sw: 0, c: 'none' }) + L([[x + 4, y + 14], [x + 9, y + 14], [x + 9, y + 7], [x + 16, y + 7], [x + 16, y + 15], [x + 21, y + 15], [x + 21, y + 9], [x + 30, y + 9]], { c: ORANGE, sw: .5 }) + P(`M${x - 4} ${y + 25.4}L${x} ${y + 22}H${x + 34}L${x + 38} ${y + 25.4}Z`, { fill: PANEL, sw: .4 }) + T(x + 17, y + 30, t, { size: 3.4, w: 600, a: 'middle' });
const router = (x, y, t) => R(x, y, 34, 9, { fill: '#fff', sw: .4, r: 1.2 }) + [6, 12, 18, 24].map(d => R(x + d, y + 3, 4, 3.4, { fill: PANEL, r: .2, sw: .22 })).join('') + L([[x + 5, y], [x + 3, y - 10]], { sw: .5 }) + L([[x + 29, y], [x + 31, y - 10]], { sw: .5 }) + T(x + 17, y + 13.4, t, { size: 3.4, w: 600, a: 'middle' });
/** A small device under test with its plus and minus pads at the top. */
const board = (x, y, o = {}) => R(x, y, 44, 30, { fill: '#fff', sw: .4, r: 1.6 }) + [[3, 27], [41, 27]].map(([a, b]) => C(x + a, y + b, 1.2)).join('') + R(x + 15, y + 12, 13, 12, { fill: PANEL, r: .4 }) + [0, 1, 2, 3].map(i => L([[x + 13.4, y + 13.8 + i * 2.8], [x + 15, y + 13.8 + i * 2.8]], { sw: .35 }) + L([[x + 28, y + 13.8 + i * 2.8], [x + 29.6, y + 13.8 + i * 2.8]], { sw: .35 })).join('') + R(x + 33, y + 13, 6, 3, { fill: PANEL, r: .2 }) + R(x + 33, y + 19, 6, 3, { fill: PANEL, r: .2 }) + R(x + 5, y + 13, 4, 8, { fill: PANEL, r: .2 })
  + C(x + 12, y + 4.5, 1.7, { fill: '#F0E2B6' }) + C(x + 32, y + 4.5, 1.7, { fill: '#F0E2B6' }) + T(x + 12, y + 10.6, '−', { size: 3.8, w: 800, a: 'middle' }) + T(x + 32, y + 10.6, '+', { size: 3.8, w: 800, a: 'middle', fill: RED }) + T(x + 22, y + 34.4, o.t ?? 'Your device', { size: 3.4, w: 700, a: 'middle' });
let clipN = 0;
/** A window on a view of the case. x1, x2: along the case, z1, z2: up, all in mm of the case. */
const windowOn = (which, v, wx, wy, s, [x1, x2], [z1, z2], o = {}) => { const id = `hv${++clipN}`, w = (x2 - x1) * s, h = (z2 - z1) * s; return `<clipPath id="${id}"><rect x="${n(wx)}" y="${n(wy)}" width="${n(w)}" height="${n(h)}" rx=".8"/></clipPath>` + R(wx, wy, w, h, { fill: PANEL, sw: 0, c: 'none', r: .8 }) + `<g clip-path="url(#${id})">${view(which, v, wx - x1 * s, wy + z2 * s, s, o)}</g>` + R(wx, wy, w, h, { sw: .3, c: RULE, r: .8 }); };

for (const [name, which] of [['full', 'full'], ['solo', 'standalone']]) { // what you need
  const full = name === 'full', cap = (x, a, b) => T(x, 70, a, { size: 2.9, w: 700, a: 'middle' }) + (b ? T(x, 74, b, { size: 2.6, a: 'middle', fill: MUTED }) : ''), num = (k, x) => C(x, 81, 2.5, { fill: ORANGE, sw: .35 }) + T(x, 82.05, String(k), { size: 3, w: 800, a: 'middle' });
  let b = full ? front(5, 57, .32) : view('standalone', 'front', 6, 50, .3), k = 1;
  b += cap(21, full ? 'The unit' : 'The unit', full ? 'on its feet' : 'standalone') + num(k++, 21);
  const xs = full ? [52, 80, 107, 132, 158] : [58, 94, 128, 158]; let i = 0;
  if (full) { const x = xs[i++]; b += cable(`M${x} 32V44Q${x} 52 ${x - 6} 52T${x - 10} 58`, { w: 1.9 }) + G(x, 14, .8, c13) + cap(x, 'Mains cable', 'IEC C13') + num(k++, x); }
  { const x = xs[i++]; b += cable(`M${x - 5} 31V48Q${x - 5} 57 ${x + 2} 57T${x + 9} 48V42`, { w: 1.6 }) + G(x - 5, 10, .78, charger()) + G(x + 9, 21, .7, usbc) + cap(x, full ? 'Or a USB-C charger' : 'USB-C charger', 'and cable for 3 A') + num(k++, x); }
  { const x = xs[i++]; b += cable(`M${x - 6} 36V48Q${x - 6} 57 ${x} 57T${x + 6} 48V36`, { w: 1.7 }) + G(x - 6, 12, .74, usba) + G(x + 6, 13.4, .74, usbb) + cap(x, 'Data cable', 'USB, or Ethernet') + num(k++, x); }
  { const x = xs[i++]; for (const [d, c] of [[-4, INK], [4, RED]]) b += P(`M${x + d} 34V46Q${x + d} 52 ${x + d * 1.4} 58`, { sw: 1.1, c }) + G(x + d, 10, .72, banana(c)); b += cap(x, 'Two leads', '4 mm plugs') + num(k++, x); }
  { const x = xs[i++]; for (const [d, c] of [[-2.4, INK], [2.4, RED]]) b += L([[x + d, 12], [x + d, 18]], { sw: .5, c: '#B8860B' }) + P(`M${x + d} 18V34C${x + d} 42 ${x - d} 44 ${x - d} 50V58`, { sw: .8, c }); b += cap(x, 'Thin wire', 'sense, trigger') + num(k++, x); }
  save('hw-need-' + name, 174, 85, b);

  // power and network at the left side: x of the view is the depth of the unit, its front to the right
  const s = 1.7, wx = 8, wy = 6, x1 = 0, x2 = 66, z1 = full ? -14.4 : -12.4, z2 = full ? 24 : 28.7, X = y => wx + (y - x1) * s, yb = wy + (z2 - z1) * s, zy = z => wy + (z2 - z) * s;
  const win = windowOn(which, 'left', wx, wy, s, [x1, x2], [z1, z2]), front2 = arrow([[X(x2) - 12, yb + 4], [X(x2), yb + 4]], { sw: .3 }) + T(X(x2) - 13.4, yb + 5.2, 'Front', { size: 3.4, w: 600, a: 'end' });
  const go = (x, z) => arrow([[x, yb + 7], [x, zy(z) + .6]], { c: ORANGE, sw: .9, s: 3 });
  save('hw-usbc-' + name, 128, yb + 50, win + front2 + go(X(13.2), .9) + G(X(13.2), yb + 9, 1.05, usbc) + cable(`M${X(13.2)} ${yb + 39}V${yb + 41}Q${X(13.2)} ${yb + 46} ${X(13.2) + 8} ${yb + 46}H76Q84 ${yb + 46} 84 ${yb + 40}V${yb + 37.6}`, { w: 2.1 }) + G(84, yb + 12, 1, charger(28))
    + T(X(13.2) + 9, yb + 20, 'USB-C', { size: 3.6, w: 700 }) + T(X(13.2) + 9, yb + 24, 'power in', { size: 3.2, fill: MUTED }));
  const ye = yb + 48, xb = X(31.2), xe = X(50.5);
  save('hw-net-' + name, 162, yb + 64, win + front2 + go(xb, 1.4) + go(xe, 1.4) + G(xb, yb + 9, 1, usbb) + G(xe, yb + 9, 1, rj45)
    + cable(`M${xb} ${yb + 41}V${ye + 4}Q${xb} ${ye + 9} ${xb - 5} ${ye + 9}H50Q46 ${ye + 9} 46 ${ye + 5}V${yb + 50}Q46 ${yb + 47} 43 ${yb + 47}H41`, { w: 1.9 }) + laptop(6, yb + 28, 'Computer')
    + cable(`M${xe} ${yb + 30}V${yb + 41}Q${xe} ${yb + 46} ${xe + 5} ${yb + 46}H121`, { w: 1.7 }) + router(121, yb + 41.5, 'Router or switch')
    + T(xb - 9.4, yb + 19, 'USB-B', { size: 3.6, w: 700, a: 'end' }) + T(xe + 8, yb + 19, 'Ethernet', { size: 3.6, w: 700 }) + T(121 + 17, yb + 21, 'One of the two', { size: 3.4, w: 700, a: 'middle' }) + T(121 + 17, yb + 25.6, 'is enough', { size: 3.2, a: 'middle', fill: MUTED }));

  // leads at the front
  for (const sense of [false, true]) {
    const q = 1.7, ax = 14, ay = 6, fx = [-2, 78], fz = full ? [-9, 20] : [-12.4, 28.7], FX = x => ax + (x - fx[0]) * q, by = ay + (fz[1] - fz[0]) * q, FY = z => ay + (fz[1] - z) * q, bx = FX(50) - 22, top = by + 24, pads = [bx + 12, bx + 32];
    let g = windowOn(which, 'front', ax, ay, q, fx, fz) + board(bx, top);
    for (const [x, pad, c, d] of [[40.5, pads[0], INK, -1], [59.5, pads[1], RED, 1]]) g += P(`M${FX(x)} ${FY(8.2) + 1}V${by + 8}C${FX(x)} ${by + 16} ${pad} ${by + 14} ${pad} ${top + 4.5}`, { sw: 1.7, c }) + C(pad, top + 4.5, 1.1, { fill: '#F0E2B6' }) + C(FX(x), FY(8.2), 4.4, { fill: c, sw: .4 }) + C(FX(x), FY(8.2), 2, { fill: '#fff', sw: .3 });
    if (sense) { for (const [x, pad, c, side] of [[26.55, pads[0], INK, -1], [29.05, pads[1], RED, 1]]) g += side < 0
        ? P(`M${FX(x)} ${FY(8.2)}V${by + 10}Q${FX(x)} ${top + 4.5} ${pad - 1.8} ${top + 4.5}`, { sw: .7, c })
        : P(`M${FX(x)} ${FY(8.2)}V${by + 5}C${FX(x)} ${top - 4} ${pad - 12} ${top - 3} ${pad - 1.6} ${top + 3.6}`, { sw: .7, c });
      g += T(FX(25.91) - 3, by + 11, 'Thin sense wires', { size: 3.4, w: 700, a: 'end' }) + T(FX(25.91) - 3, by + 15.6, 'to the same two points', { size: 3.2, a: 'end', fill: MUTED }); }
    g += T(FX(63), by + 11, 'Red, plus', { size: 3.4, w: 700, fill: RED }) + (sense ? T(FX(63), by + 15.6, 'carries the current', { size: 3.2, fill: MUTED }) : T(FX(37), by + 11, 'Black, minus', { size: 3.4, w: 700, a: 'end' }));
    save(`hw-${sense ? 'sense' : 'leads'}-${name}`, 164, by + 62, g);
  }
}
{ // a heat-set insert, cut open
  const BR = '#E8C86A', PL = '#D9D9D9', y = 40;
  const plastic = (x, hole) => P(`M${x - 20} ${y}H${x - hole}V${y + 17}H${x + hole}V${y}H${x + 20}V${y + 24}H${x - 20}Z`, { fill: PL }) + [...Array(8)].map((_, i) => { const a = x - 18 + i * 4.4; return Math.abs(a + 2 - x) < hole + 2.6 ? L([[a, y + 23], [a + 3.4, y + 18.6]], { sw: .15, c: MUTED }) : L([[a, y + 23], [a + 3.4, y + 18.6]], { sw: .15, c: MUTED }) + L([[a, y + 12], [a + 3.4, y + 7.6]], { sw: .15, c: MUTED }); }).join('');
  const insert = (x, t, r = 0) => `<g transform="translate(${x} ${t})${r ? ` rotate(${r} 0 7)` : ''}">` + R(-6.4, 0, 12.8, 14, { fill: BR, r: .5 }) + R(-3.6, 0, 7.2, 14, { fill: '#fff', r: .1, sw: .25 }) + [2, 4, 6, 8, 10, 12].map(d => L([[-6.4, d], [-3.6, d]], { sw: .15 }) + L([[3.6, d], [6.4, d]], { sw: .15 })).join('') + '</g>';
  const iron = (x, t) => P(`M${x - 3} ${t + 10}V${t}H${x - 7}V${t - 7}L${x - 4.4} ${t - 11}V${t - 20}H${x + 4.4}V${t - 11}L${x + 7} ${t - 7}V${t}H${x + 3}V${t + 10}Z`, { fill: '#fff', sw: .4 });
  const lab = (x, k, a, q) => C(x - 17, y + 31.4, 2.5, { fill: ORANGE, sw: .35 }) + T(x - 17, y + 32.45, String(k), { size: 3, w: 800, a: 'middle' }) + T(x - 13, y + 32.4, a, { size: 2.9, w: 700 }) + T(x - 13, y + 36.4, q, { size: 2.6, fill: MUTED });
  const down = (x, a, b) => arrow([[x, a], [x, b]], { c: ORANGE, sw: .9, s: 3 });
  let b = plastic(26, 5.4) + insert(26, y - 14) + iron(26, y - 14) + down(41, 14, 27) + lab(26, 1, 'Iron on the insert', 'About 230 °C');
  b += plastic(84, 6.4) + insert(84, y - 6) + iron(84, y - 6) + down(99, 20, 33) + lab(84, 2, 'Press slowly', 'Straight down');
  b += plastic(142, 6.4) + insert(142, y) + L([[122, y], [162, y]], { sw: .5, c: ORANGE, dash: '1.4 .9' }) + T(142, y - 4, 'Flush with the surface', { size: 2.8, w: 700, a: 'middle' }) + lab(142, 3, 'Take the iron off', 'Let it cool');
  b += T(47, y + 22, 'Plastic', { size: 2.6, fill: MUTED, a: 'start' }) + T(9, y - 6, 'Insert', { size: 2.6, fill: MUTED }) + L([[17, y - 7], [19.4, y - 7]], { sw: .2, c: MUTED });
  save('hw-insert', 168, 80, b);
}
