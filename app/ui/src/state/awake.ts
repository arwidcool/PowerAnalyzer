// Keeps the unit's stream at full speed while this page is hidden. The unit holds about 0.1 s of samples; a browser runs
// a hidden page at the lowest priority, and on a busy PC that stops it for seconds: most samples were lost. A page that
// plays something keeps its priority: a constant level, which no speaker turns into sound. It runs all the time the unit
// is live: started only when the page goes hidden, it came seconds late. Browsers allow it from the first click or key on.
import { effect } from '@preact/signals';
import { link } from './stream';

/** The least Chrome counts as playing: 0.00025. */
const LEVEL = 0.0003;
let on: AudioContext | null = null;

function set(want: boolean) {
  if (want === !!on) return;
  if (!want) { void on!.close(); on = null; return; }
  try {
    const c = new AudioContext(), k = new ConstantSourceNode(c, { offset: LEVEL });
    k.connect(c.destination); k.start(); on = c;
  } catch { /* no sound output: nothing to hold on to */ }
}
let used = false;
const look = () => set(link.value?.kind === 'device' && used);
export function keepAwake() {
  // Not every key counts for the browser: until it plays, each one is tried.
  const first = () => { used = true; look(); if (on?.state === 'suspended') void on.resume().catch(() => {}); };
  for (const e of ['pointerup', 'keyup']) addEventListener(e, first, true);
  effect(look);
}
