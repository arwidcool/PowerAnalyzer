// Formulas of the Math tab: text to a checked list of steps the engine runs over every raw sample (pa-dsp
// formula.rs). Written by hand: a tokenizer, a small parser and a unit check. Pure, so the node tests run it.
//
// Units are powers of volt, ampere and second. Names: I, V and P are the sample's current, voltage and power, t is the
// time from the left edge of what is shown.

export type Dim = [v: number, a: number, s: number];
const PLAIN: Dim = [0, 0, 0], VOLT: Dim = [1, 0, 0], AMP: Dim = [0, 1, 0], WATT: Dim = [1, 1, 0], SEC: Dim = [0, 0, 1], HERTZ: Dim = [0, 0, -1];

export class FormulaError extends Error {}
const fail = (m: string): never => { throw new FormulaError(m); };

/* ---------- units ---------- */
const UNITS: Record<string, [Dim, number]> = {
  V: [VOLT, 1], A: [AMP, 1], W: [WATT, 1], s: [SEC, 1], Hz: [HERTZ, 1], ohm: [[1, -1, 0], 1], Ohm: [[1, -1, 0], 1], 'Ω': [[1, -1, 0], 1], '\u2126': [[1, -1, 0], 1],
  C: [[0, 1, 1], 1], J: [[1, 1, 1], 1], F: [[-1, 1, 1], 1], H: [[1, -1, 1], 1], S: [[-1, 1, 0], 1],
  Ah: [[0, 1, 1], 3600], Wh: [[1, 1, 1], 3600], min: [SEC, 60], h: [SEC, 3600], '%': [PLAIN, 0.01],
};
const PREFIX: Record<string, number> = { p: 1e-12, n: 1e-9, u: 1e-6, 'µ': 1e-6, 'μ': 1e-6, m: 1e-3, k: 1e3, M: 1e6, G: 1e9 };
const NO_PREFIX = new Set(['min', 'h', '%']);
/** What the letters behind a number mean, null when they are no unit. */
function unitIn(s: string): [Dim, number] | null {
  if (UNITS[s]) return UNITS[s];
  const k = PREFIX[s[0]], u = s.slice(1);
  if (k === undefined) return null;
  if (!u) return [PLAIN, k];
  return UNITS[u] && !NO_PREFIX.has(u) ? [UNITS[u][0], UNITS[u][1] * k] : null;
}
const NAMED: [string, Dim][] = [['V', VOLT], ['A', AMP], ['W', WATT], ['s', SEC], ['Hz', HERTZ], ['Ω', [1, -1, 0]], ['C', [0, 1, 1]], ['J', [1, 1, 1]], ['S', [-1, 1, 0]], ['F', [-1, 1, 1]], ['H', [1, -1, 1]]];
const same = (a: Dim, b: Dim) => a.every((x, i) => Math.abs(x - b[i]) < 1e-9);
const SUP: Record<string, string> = { 0: '⁰', 1: '¹', 2: '²', 3: '³', 4: '⁴', 5: '⁵', 6: '⁶', 7: '⁷', 8: '⁸', 9: '⁹' };
const pow = (u: string, n: number) => (n === 1 ? u : Number.isInteger(n) ? u + String(n).split('').map(c => SUP[c] ?? c).join('') : `${u}^${+n.toFixed(3)}`);
/** The unit as text, and whether an SI prefix may stand before it (not before a square: mA² is something else). */
export function unitName(d: Dim): { text: string; prefix: boolean } {
  for (const [n, u] of NAMED) if (same(d, u)) return { text: n, prefix: true };
  // One named unit over seconds or times seconds reads better than its parts.
  for (const [n, u] of NAMED) if (n !== 's' && n !== 'Hz') {
    if (same(d, [u[0], u[1], u[2] - 1])) return { text: `${n}/s`, prefix: true };
    if (same(d, [u[0], u[1], u[2] + 1])) return { text: `${n}·s`, prefix: true };
    if (same(d, [u[0] * 2, u[1] * 2, u[2] * 2])) return { text: `${n}²`, prefix: false };
  }
  const b = ['V', 'A', 's'], up = b.map((u, i) => (d[i] > 1e-9 ? pow(u, d[i]) : '')).filter(Boolean), down = b.map((u, i) => (d[i] < -1e-9 ? pow(u, -d[i]) : '')).filter(Boolean);
  if (!up.length && !down.length) return { text: '', prefix: true };
  return { text: (up.join('·') || '1') + (down.length ? `/${down.length > 1 ? `(${down.join('·')})` : down[0]}` : ''), prefix: up.length > 0 && !/[²³⁴-⁹^]/.test(up[0]) };
}
/** The unit in a message. */
const say = (d: Dim) => unitName(d).text || 'a plain number';

/* ---------- parser ---------- */
type Tok = { k: 'num'; v: number; d: Dim; s: string } | { k: 'name'; s: string } | { k: 'op'; s: string };
function tokens(src: string): Tok[] {
  const out: Tok[] = [];
  let i = 0;
  while (i < src.length) {
    const c = src[i];
    if (/\s/.test(c)) { i++; continue; }
    if ('+-*/^(),'.includes(c)) { out.push({ k: 'op', s: c }); i++; continue; }
    if (c === '·' || c === '×') { out.push({ k: 'op', s: '*' }); i++; continue; }
    const m = /^(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?/.exec(src.slice(i));
    if (m) {
      i += m[0].length;
      const u = /^\s*([A-Za-zµμΩ\u2126%]+)(?!\s*\(|[A-Za-z0-9_])/.exec(src.slice(i)), q = u ? unitIn(u[1]) : null;
      const n = Number(m[0]);
      if (q) { i += u![0].length; out.push({ k: 'num', v: n * q[1], d: q[0], s: m[0] + u![0] }); } else out.push({ k: 'num', v: n, d: PLAIN, s: m[0] });
      continue;
    }
    const w = /^[A-Za-z_][A-Za-z0-9_]*/.exec(src.slice(i));
    if (w) { out.push({ k: 'name', s: w[0] }); i += w[0].length; continue; }
    fail(`Unknown sign: ${c}`);
  }
  return out;
}

/** Step numbers of pa-dsp formula.rs. */
const OP = { c: 0, I: 1, V: 2, P: 3, t: 4, '+': 10, '-': 11, '*': 12, '/': 13, '^': 14, neg: 15, abs: 20, sqrt: 21, log10: 22, integral: 30, deriv: 31, lowpass: 32, rms: 33, mean: 34, min2: 35, max2: 36, min: 37, max: 38 } as const;
/** `warm`: seconds of data it needs before its first value. `sum`: an integral inside, which starts at the left edge. */
interface Node { d: Dim; steps: number[]; val: number | null; warm: number; sum: boolean; early: boolean }
export interface Formula { prog: Float64Array; dim: Dim; unit: string; prefix: boolean;
  /** Seconds to read before the span so the first value is at its left edge; 0 with an integral inside a window. */
  before: number;
  /** Seconds before the first value after a gap. */
  warm: number;
  /** It adds up: drawn on a linear axis. */
  adds: boolean;
  /** An RMS, a smallest or a largest value: means of many samples would give a wrong one. */
  rawOnly: boolean }

export const SPS = 400_000, T_MAX = 10;
const VARS: Record<string, [number, Dim]> = { I: [OP.I, AMP], V: [OP.V, VOLT], P: [OP.P, WATT], T: [OP.t, SEC] };
export const FUNCS = ['abs', 'sqrt', 'log10', 'integral', 'deriv', 'lowpass', 'rms', 'mean', 'min', 'max'];
const ARGS: Record<string, number> = { lowpass: 2, rms: 2, mean: 2, min: 2, max: 2 };
const USE: Record<string, string> = { lowpass: 'lowpass(I, 100 Hz)', rms: 'rms(I, 1 s)', mean: 'mean(I, 1 s)', min: 'min(I, 1 mA)', max: 'max(I, 1 mA)' };

const konst = (v: number, d: Dim): Node => ({ d, steps: [OP.c, v], val: v, warm: 0, sum: false, early: false });
function two(op: number, a: Node, b: Node, d: Dim, f: (x: number, y: number) => number): Node {
  if (a.val !== null && b.val !== null) return konst(f(a.val, b.val), d);
  return { d, steps: [...a.steps, ...b.steps, op], val: null, warm: Math.max(a.warm, b.warm), sum: a.sum || b.sum, early: a.early || b.early };
}
function one(op: number, a: Node, d: Dim, f: (x: number) => number): Node {
  if (a.val !== null) return konst(f(a.val), d);
  return { ...a, d, steps: [...a.steps, op], val: null };
}
/** A step with memory: `arg` its constant, `w` seconds more before a value. */
const held = (op: number, a: Node, d: Dim, w: number, arg?: number): Node =>
  ({ d, steps: [...a.steps, op, ...(arg === undefined ? [] : [arg])], val: null, warm: a.warm + w, sum: a.sum, early: a.early || a.sum });

function parse(toks: Tok[]): Node {
  let i = 0, deep = 0;
  const peek = (s: string) => { const t = toks[i]; return !!t && t.k === 'op' && t.s === s; };
  const text = (t: Tok | undefined) => (t ? t.s.trim() : 'the end');

  function sum(): Node {
    let a = product();
    while (peek('+') || peek('-')) {
      const op = toks[i++].s as '+' | '-', b = product();
      if (!same(a.d, b.d)) fail(`${cap(say(a.d))} and ${say(b.d)} cannot be ${op === '+' ? 'added' : 'subtracted'}.`);
      a = two(OP[op], a, b, a.d, op === '+' ? (x, y) => x + y : (x, y) => x - y);
    }
    return a;
  }
  function product(): Node {
    let a = sign();
    while (peek('*') || peek('/')) {
      const op = toks[i++].s as '*' | '/', b = sign(), k = op === '*' ? 1 : -1;
      if (op === '/' && b.val === 0) fail('Division by zero.');
      a = two(OP[op], a, b, a.d.map((x, j) => x + k * b.d[j]) as Dim, op === '*' ? (x, y) => x * y : (x, y) => x / y);
    }
    return a;
  }
  function sign(): Node {
    if (++deep > 200) fail('Too many brackets.');
    try {
      if (peek('+')) { i++; return sign(); }
      if (peek('-')) { i++; const a = sign(); return one(OP.neg, a, a.d, x => -x); }
      return power();
    } finally { deep--; }
  }
  function power(): Node {
    const a = atom();
    if (!peek('^')) return a;
    i++;
    const b = sign();
    if (!same(b.d, PLAIN)) fail('A power must be a plain number.');
    if (b.val === null && !same(a.d, PLAIN)) fail(`${cap(say(a.d))} needs a fixed power.`);
    return two(OP['^'], a, b, b.val === null ? PLAIN : a.d.map(x => x * b.val!) as Dim, Math.pow);
  }
  function atom(): Node {
    const t = toks[i];
    if (!t) return fail('The formula stops too early.');
    if (t.k === 'num') { i++; follow(t); return konst(t.v, t.d); }
    if (t.k === 'name') {
      i++;
      if (peek('(')) return call(t.s);
      const v = VARS[t.s.toUpperCase()];
      if (!v) return fail(FUNCS.includes(t.s.toLowerCase()) ? `${t.s} needs brackets.` : `Unknown name: ${t.s}`);
      follow(t);
      return { d: v[1], steps: [v[0]], val: null, warm: 0, sum: false, early: false };
    }
    if (t.s === '(') {
      i++; const a = sum();
      if (!peek(')')) fail(toks[i] ? `Unexpected ${text(toks[i])}` : 'Closing bracket missing.');
      i++; follow({ k: 'op', s: ')' }); return a;
    }
    return fail(t.s === ')' ? 'Value missing before the bracket.' : `Value missing before ${t.s}`);
  }
  /** A value right behind a value: an operator is missing. */
  function follow(a: Tok) {
    const t = toks[i];
    if (t && (t.k !== 'op' || t.s === '(')) fail(`Operator missing between ${text(a)} and ${text(t)}.`);
  }
  function call(name: string): Node {
    const f = name.toLowerCase();
    if (!FUNCS.includes(f)) fail(`Unknown function: ${name}`);
    i++;
    const args: Node[] = [];
    if (!peek(')')) for (;;) { args.push(sum()); if (peek(',')) { i++; continue; } break; }
    if (!peek(')')) fail(toks[i] ? `Unexpected ${text(toks[i])}` : 'Closing bracket missing.');
    i++; follow({ k: 'op', s: ')' });
    const want = ARGS[f] ?? 1;
    if (args.length !== want) fail(want === 1 ? `${f} takes one value.` : `Use ${USE[f]}.`);
    const [a, b] = args;
    const vary = () => { if (a.val !== null) fail(`${f} needs I, V, P or t.`); };
    switch (f) {
      case 'abs': return one(OP.abs, a, a.d, Math.abs);
      case 'sqrt': return one(OP.sqrt, a, a.d.map(x => x / 2) as Dim, Math.sqrt);
      case 'log10':
        if (!same(a.d, PLAIN)) fail(`log10 needs a plain number. Divide by 1 ${say(a.d)}.`);
        return one(OP.log10, a, PLAIN, Math.log10);
      case 'integral': vary(); { const r = held(OP.integral, a, [a.d[0], a.d[1], a.d[2] + 1], 0); return { ...r, sum: true, early: a.early || a.sum }; }
      case 'deriv': vary(); return { ...held(OP.deriv, a, [a.d[0], a.d[1], a.d[2] - 1], 1 / SPS) };
      case 'lowpass': {
        vary();
        if (b.val === null || !same(b.d, HERTZ)) fail(`lowpass needs a frequency. Use ${USE.lowpass}.`);
        if (!(b.val! > 0 && b.val! < SPS / 2)) fail('lowpass goes up to 200 kHz.');
        const w = 5 / (2 * Math.PI * b.val!);
        if (w > 2 * T_MAX) fail('lowpass starts at 0.04 Hz.');
        return held(OP.lowpass, a, a.d, w + 5 / SPS, b.val!);
      }
      case 'min': case 'max':
        // A fixed time as second value is a sliding window, except when times are compared.
        if (!(b.val !== null && same(b.d, SEC) && !same(a.d, SEC))) {
          if (!same(a.d, b.d)) fail(`${cap(say(a.d))} and ${say(b.d)} cannot be compared.`);
          return two(OP[`${f}2`], a, b, a.d, f === 'min' ? Math.min : Math.max);
        }
        return slide(f);
      default: return slide(f as 'rms' | 'mean');
    }
    function slide(g: 'rms' | 'mean' | 'min' | 'max'): Node {
      vary();
      if (b.val === null || !same(b.d, SEC)) fail(`${g} needs a time. Use ${USE[g] === USE.min || USE[g] === USE.max ? `${g}(I, 1 s)` : USE[g]}.`);
      if (!(b.val! >= 1 / SPS && b.val! <= T_MAX)) fail(`Window: 2.5 µs to ${T_MAX} s.`);
      return held(OP[g], a, a.d, b.val!, b.val!);
    }
  }
  const r = sum();
  if (toks[i]) fail(peek(')') ? 'One closing bracket too many.' : `Unexpected ${text(toks[i])}`);
  return r;
}
const cap = (s: string) => (s === 'a plain number' ? 'A plain number' : s);

/** Checks a formula. Throws a FormulaError with a plain message. */
export function compile(src: string): Formula {
  if (!src.trim()) fail('Type a formula.');
  if (src.length > 200) fail('Formula too long.');
  const n = parse(tokens(src)), u = unitName(n.d);
  if (n.val !== null && !isFinite(n.val)) fail('The formula has no value.');
  return { prog: Float64Array.from(n.steps), dim: n.d, unit: u.text, prefix: u.prefix, before: n.early ? 0 : n.warm, warm: n.warm, adds: n.sum || n.early, rawOnly: /\b(rms|min|max)\s*\(/i.test(src) };
}

/** "R = V / I" as name and formula. No name: "". */
export function splitName(txt: string): { name: string; src: string } {
  const k = txt.indexOf('=');
  if (k < 0) return { name: '', src: txt.trim() };
  const name = txt.slice(0, k).trim(), src = txt.slice(k + 1).trim();
  if (!name) fail('Name missing before =.');
  if (!/^[A-Za-z][A-Za-z0-9_]{0,11}$/.test(name)) fail('Name: up to 12 letters and digits.');
  if (VARS[name.toUpperCase()] && name.length === 1 && name !== 'T') fail(`${name} is taken.`);
  if (FUNCS.includes(name.toLowerCase())) fail(`${name} is taken.`);
  return { name, src };
}

/* ---------- numbers ---------- */
const PRE: [number, string][] = [[1e9, 'G'], [1e6, 'M'], [1e3, 'k'], [1, ''], [1e-3, 'm'], [1e-6, 'µ'], [1e-9, 'n'], [1e-12, 'p']];
/** Engineering text from pico to giga: "10.52 kΩ". */
export function engx(v: number, unit: string, d = 4, prefix = true): string {
  if (!isFinite(v)) return '-';
  const a = Math.abs(v);
  if (a === 0) return `0 ${unit}`.trim();
  if (!prefix || !unit) return `${a >= 1e-3 && a < 1e6 ? +v.toPrecision(d) : v.toExponential(d - 1)} ${unit}`.trim();
  const [k, p] = PRE.find(([k]) => a >= k * 0.99995) ?? PRE[PRE.length - 1], x = v / k;
  return `${x.toFixed(Math.max(0, d - String(Math.floor(Math.abs(x))).length))} ${p}${unit}`;
}
