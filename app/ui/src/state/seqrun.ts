// Running a sequence from the app: its commands, the recording of its marked steps and the end that stays on. The place in
// the run comes from SOUR:SEQ?, asked by the poll of unit.ts, and is counted on by the clock between two answers.
import { effect, signal } from '@preact/signals';
import { runCommands, startCommands, type Step } from './seqmath';
import { place, sentSteps, stayEnd, stayWhy, wantRec, type AtEnd } from './seqrec';
import { faultList, faultWhy, trips, send, sendAll, seqLive, unit, has } from './unit';
import { link } from './stream';
import { rec, startRecording, stopRecording } from './record';
import { activeTab } from './capture';
import { bootBusy } from './bootflag';
import { showToast } from './ui';

interface Run { steps: Step[]; repeat: number; end: AtEnd; sent: number; link: unknown; began: number }
/** The run this app started, until it ends. */
export const seqRun = signal<Run | null>(null);
/** The unit's last place in the run: seconds, and the time of the answer. */
let at: { e: number; at: number } | null = null;
let timer = 0 as unknown as ReturnType<typeof setInterval>;
/** `ours`: the running recording is this run's. `skip`: this stretch is not recorded, refused or stopped by hand. */
let ours = false, skip = false, busy = false, ending = false;
const now = () => performance.now() / 1000;

/** Step and repeat to show, in the editor's own counting. */
export function seqPlace(n: number) {
  const l = seqLive.value, r = seqRun.value;
  if (!l?.on) return null;
  return { ...place(r?.steps.length ?? n, r && { steps: r.sent, written: r.end === 'stay' }, l.step, l.repeat), waits: l.waits, seconds: l.seconds };
}

async function recOn() {
  if (busy || ours || skip || rec.peek()) return;   // the user's own recording holds the step already
  busy = true;
  try { await startRecording(true); ours = !!rec.peek(); skip = !ours; } finally { busy = false; }
  if (!seqRun.peek()) void recOff();   // the run ended while the file was opened
}
async function recOff() {
  if (busy || !ours) return;
  busy = true;
  const tab = activeTab.peek();
  try { if (rec.peek()) await stopRecording(); activeTab.value = tab; } finally { ours = false; busy = false; }
}
function finish() { clearInterval(timer); seqRun.value = null; at = null; ending = false; skip = false; void recOff(); }

/** Every 50 ms while a run of this app goes. */
function tick() {
  const r = seqRun.peek(), l = seqLive.peek();
  if (!r) return;
  if (link.peek() !== r.link) { finish(); return; }
  if (ours && !busy && !rec.peek()) { ours = false; skip = true; }
  if (!at || !l || l.waits) return;
  if (r.end === 'stay' && l.on && l.step >= r.sent) {
    // Past the last step: the unit keeps the voltage it has, with the last step's current limit.
    if (ending) return;
    ending = true;
    void sendAll(stayEnd(r.steps)).then(ok => { if (ok) finish(); else setTimeout(() => { ending = false; }, 1000); });
    return;
  }
  if (wantRec(r.steps, r.repeat, at.e + now() - at.at, ours)) void recOn(); else { skip = false; void recOff(); }
}

effect(() => {
  const l = seqLive.value, r = seqRun.peek();
  if (!l || !r) return;
  if (l.on) { at = l.waits ? null : { e: l.seconds, at: now() }; return; }
  // Ended by itself, a stop, a fault or the current stop. A short run can be over before the first answer.
  if (at || now() - r.began > 1) finish();
});

export async function startSequence(steps: Step[], repeat: number, end: AtEnd): Promise<boolean> {
  if (bootBusy.peek()) { showToast('Repeat start-up is running.', 4000, { kind: 'error' }); return false; }
  if (faultList.peek().length) { showToast(trips.peek().length ? 'Sequence refused: clear the fault first.' : faultWhy(), 5000, { kind: 'error' }); return false; }
  const no = end === 'stay' ? stayWhy(steps.length, repeat) : null;
  if (no) { showToast(`Stay on refused: ${no}`, 5000, { kind: 'error' }); return false; }
  if (seqRun.peek()) finish();
  const s = sentSteps(steps, repeat, end), cmds = runCommands(s.steps, s.repeat), cut = cmds.indexOf('SOUR:SEQ:STAT ON');
  const run: Run = { steps, repeat, end, sent: s.steps.length, link: link.peek(), began: Infinity };
  if (!(await sendAll(cmds.slice(0, cut)))) return false;
  seqRun.value = run; at = null; skip = false;
  if (steps.some(x => x.rec) && rec.peek()) showToast('Already recording. The steps go into it.', 4000);
  // The first step is recorded: the file is open before the unit starts.
  else if (wantRec(steps, repeat, 0, false)) await recOn();
  seqRun.value = { ...run, began: now() };
  if (!(await sendAll([...(unit.peek().output === true || has('SEQSTART') ? [] : startCommands(s.steps[0])), ...cmds.slice(cut)]))) { finish(); return false; }
  if (seqRun.peek()) { clearInterval(timer); timer = setInterval(tick, 50); }
  return true;
}
export const stopSequence = () => send('SOUR:SEQ:STAT OFF');
