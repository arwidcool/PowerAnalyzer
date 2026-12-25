// The agent port (mockup screens 11 and 76): what a connected agent may ask, and the answers. Off until the user turns it
// on, then reading only. Only the user can allow control, for one agent and this unit, never past a restart. Every line goes through the guarded link, so the device
// limits and View only hold for agents too. Messages: {"id":1,"method":"get_readout","params":{}} and back
// {"id":1,"result":{}} or {"id":1,"error":"..."}.
import { signal, effect } from '@preact/signals';
import { desk, isDesktop } from '@/link/desktop';
import { link, readout, nowS, windowCols, frameTick, RAW_KEEP } from './stream';
import { unit, refresh, V_MAX, I_MAX } from './unit';
import { readRefusal, viewOnly } from './viewonly';
import { maxOf } from './limits';
import { tabs } from './capture';
import { statsFor, wholeOf } from './sel';
import { rowOf } from './selmath';
import { addCall, amount, byName, callText, change, rawLine, Refused, startMode, type Call, type Gate, type Mode } from './agentcalls';
import { rawCapture } from './trigger';
import { conAdd } from './conlog';
import { showToast } from './ui';

export const AGENT_URL = 'ws://127.0.0.1:47810';
export interface Agent { id: number; name: string; control: boolean; since: Date }
export const agent = signal<Agent | null>(null);

const KEY = 'pa.agentPort';
const automated = /[?&]e2e\b/.test(location.search);
export const agentMode = signal<Mode>(automated ? 'off' : startMode(localStorage.getItem(KEY)));
export const agentError = signal<string | null>(null);
/** The last calls, newest first. */
export const calls = signal<Call[]>([]);
/** The user's choice. Control is for the agent and the unit of now: it ends with either, and is never stored. */
export async function setMode(m: Mode) {
  const was = agentMode.peek();
  agentMode.value = m; agentError.value = null;
  const a = agent.peek(); if (a) agent.value = { ...a, control: m === 'control' };
  try { localStorage.setItem(KEY, m === 'off' ? '0' : '1'); } catch { /* session only */ }
  if ((was === 'off') !== (m === 'off')) await port(m !== 'off');
}
async function port(on: boolean) {
  try { await desk('agent_port', { on }); } catch (e) { agentMode.value = 'off'; agentError.value = (e as Error).message; showToast(`Agent access off: ${(e as Error).message}`, 6000, { kind: 'error' }); }
}
export const allowControl = (on: boolean) => { if (on ? agentMode.peek() === 'read' : agentMode.peek() === 'control') void setMode(on ? 'control' : 'read'); };
export const dropAgent = () => void desk('agent_drop').catch(() => { /* already gone */ });

const CAP_MAX = RAW_KEEP - 5;
const sleep = (ms: number) => new Promise(r => setTimeout(r, ms));
/** The live view must be moving, or the figures are old. */
async function fresh() {
  if (!link.value) throw new Error('No unit connected.');
  const t = nowS(), f = frameTick.peek();
  for (let k = 0; k < 20; k++) { await sleep(50); if (frameTick.peek() !== f && nowS() > t) return; }
  throw new Error('No live data. Is the app window minimized?');
}
const fin = (x: number) => (isFinite(x) ? x : null);
function stats(t0: number, t1: number) {
  const s = windowCols(t0, t1, 1).stats, f = (v: [number, number, number]) => (s.n ? { mean: fin(v[0]), min: fin(v[1]), max: fin(v[2]) } : null);
  return { seconds: s.dur, samples: s.n, lost: s.lost, skipped: s.skipped, not_measured: s.unmeasured, amps: f(s.a), volts: f(s.v), watts: f(s.p), coulombs: s.n ? fin(s.q) : null, joules: s.n ? fin(s.e) : null };
}
const secs = (v: unknown, max: number) => { const x = Number(v); if (!(x >= 0.01 && x <= max)) throw new Error(`Seconds must be 0.01 to ${max}.`); return x; };

const RANGE_NAMES = ['LOW', 'MID', 'HIGH'];
const gate = (top: number, u: string): Gate => ({ control: agent.peek()?.control === true, viewOnly: viewOnly.peek(), link: !!link.peek(), top, unit: u });
/** One setting, through the guarded link (device limits), then what the unit says it has now. */
async function setOne(cmd: string, v: number) {
  try { await link.peek()!.scpi(`${cmd} ${+v.toFixed(6)}`); }
  catch (e) { throw (e as Error).name === 'LimitError' ? new Refused((e as Error).message, 'over the device limit') : e; }
  finally { await refresh(); }
}
const MEAS = { current: ['amps', 'coulombs'], voltage: ['volts'], power: ['watts', 'joules'] } as Record<string, string[]>;

type P = Record<string, unknown>;
const METHODS: Record<string, (p: P) => Promise<unknown>> = {
  async hello(p) {
    const a = agent.peek()!, name = String(p.name ?? '').replace(/[^\w .-]/g, '').trim().slice(0, 32);
    agent.value = { ...a, name: name || a.name };
    return { app: 'PowerAnalyzer', version: __PA_VERSION__, control: a.control, methods: Object.keys(METHODS) };
  },
  async get_readout() {
    await fresh();
    const r = readout.value, u = unit.value;
    return { volts: fin(r.volts), amps: fin(r.amps), watts: fin(r.watts), range: RANGE_NAMES[r.range] ?? null, coulombs: r.coulombs, joules: r.joules,
      output: u.output, set_volts: u.setV, limit_amps: u.limitA, faults: u.faults, unit: u.model, demo: link.value?.kind === 'demo' };
  },
  async status() {
    const l = link.value, base = { access: agentMode.peek(), view_only: viewOnly.peek(), recordings: tabs.peek().map(t => t.cap.name), limits: { volts: maxOf('V') ?? V_MAX, amps: maxOf('I') ?? I_MAX } };
    return l ? { connected: true, ...(await METHODS.get_readout({})) as object, ...base } : { connected: false, ...base };
  },
  async measure(p) {
    const all = await METHODS.get_window(p) as P, q = p.quantity;
    if (q === undefined) return all;
    if (!Object.hasOwn(MEAS, String(q))) throw new Refused('Quantity must be current, voltage or power.', 'unknown quantity');
    return Object.fromEntries(['seconds', 'samples', 'lost', 'skipped', 'not_measured', ...MEAS[String(q)]].map(k => [k, all[k]]));
  },
  record: p => METHODS.capture(p),
  async compare(p) {
    const one = (name: unknown) => {
      const t = byName(tabs.peek().map(x => ({ name: x.cap.name, id: x.id })), name), w = wholeOf(t.id), s = w && statsFor(t.id, w[0], w[1]);
      if (!s) throw new Error(`${t.name} has no samples.`);
      const r = rowOf(s);
      return { name: t.name, seconds: fin(r.dur), mean_amps: fin(r.meanI), max_amps: fin(r.maxI), coulombs: fin(r.charge), joules: fin(r.energy), lost: s.lost, skipped: s.skipped, not_measured: s.unmeasured };
    };
    const a = one(p.a), b = one(p.b);
    return { a, b, change_percent: { mean_amps: change(a.mean_amps, b.mean_amps), max_amps: change(a.max_amps, b.max_amps), coulombs: change(a.coulombs, b.coulombs), joules: change(a.joules, b.joules) } };
  },
  async set_voltage(p) { await setOne('VOLT', amount(p.volts, gate(V_MAX, 'V'))); return { set_volts: unit.peek().setV, output: unit.peek().output }; },
  async set_limit(p) { await setOne('CURR:LIM', amount(p.amps, gate(I_MAX, 'A'))); return { limit_amps: unit.peek().limitA, output: unit.peek().output }; },
  async get_window(p) { const s = secs(p.seconds ?? 2, 600); await fresh(); const t = nowS(); return stats(t - s, t); },
  async capture(p) {
    const s = secs(p.seconds ?? 2, CAP_MAX); await fresh();
    const t0 = nowS(), end = Date.now() + s * 1000 + 5000;
    while (nowS() < t0 + s) { if (!link.value || Date.now() > end) throw new Error('The live data stopped.'); await sleep(30); }
    const out = stats(t0, t0 + s);
    return { ...out, name: await rawCapture('agent', t0, t0 + s) };
  },
  async scpi(p) {
    const line = String(p.line ?? '').trim(), l = link.value;
    if (!l) throw new Error('No unit connected.');
    if (/[\r\n]/.test(line)) throw new Error('One line at a time.');
    const no = readRefusal(line);
    if (no && !agent.peek()?.control) throw new Refused(no, 'read only');
    if (no) rawLine(line, V_MAX, I_MAX);
    try { return { answer: await l.scpi(line) }; } finally { if (no) void refresh(); }
  },
};

async function onText(id: number, text: string) {
  let n: unknown = null; const name = () => agent.peek()?.name ?? 'agent';
  let said = 'call';
  const note = (bad = '') => { calls.value = addCall(calls.peek(), { t: new Date().toTimeString().slice(0, 8), text: said + (bad && `: ${bad}`), bad: !!bad }); };
  const reply = (o: object) => desk('agent_reply', { id, text: JSON.stringify({ id: n, ...o }) }).catch(() => { /* gone */ });
  try {
    const m = JSON.parse(text) as { id?: unknown; method?: string; params?: P };
    n = m.id ?? null;
    const f = Object.hasOwn(METHODS, m.method ?? '') ? METHODS[m.method!] : undefined;
    const p = m.params ?? {}; said = callText(String(m.method ?? ''), p);
    if (!f) throw new Refused('Unknown method.', 'refused, unknown');
    const result = f(p);
    conAdd('ai', `agent ${name()} > ${m.method === 'scpi' ? String(p.line).slice(0, 200) : m.method}${p.seconds ? ` ${Number(p.seconds)} s` : ''}`);
    const done = await result; if (m.method !== 'hello') note();
    await reply({ result: done });
  } catch (e) {
    const s = (e as Error).message;
    note(e instanceof Refused ? `refused, ${e.short.replace(/^refused, /, '')}` : s);
    conAdd('e', `agent ${name()}: ${s}`);
    await reply({ error: s });
  }
}

/** Once at start, desktop app only. */
export async function startAgentPort() {
  if (!isDesktop()) return;
  const { listen } = await import('@tauri-apps/api/event');
  await listen<{ kind: string; id: number; text: string }>('agent', ({ payload: e }) => {
    if (e.kind === 'open') agent.value = { id: e.id, name: 'agent', control: agentMode.peek() === 'control', since: new Date() };
    else if (agent.peek()?.id !== e.id) return;
    else if (e.kind === 'closed') { agent.value = null; allowControl(false); }
    else void onText(e.id, e.text);
  });
  // Control is for the unit the user saw when they allowed it.
  let was = link.peek();
  effect(() => { const l = link.value; if (l !== was) { was = l; allowControl(false); } });
  if (agentMode.peek() !== 'off') await port(true);
}
