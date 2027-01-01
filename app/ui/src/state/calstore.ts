// What the calibration window keeps: the user's choices, the old calibration, and the one run of this page.
import { signal } from '@preact/signals';
import { link } from './stream';
import { Guide, FIRST_CHOICE, RES, STEPS, type Choice, type Range } from './calguide';

const KEY = 'pa.calguide', OLD = 'pa.calbackup';
function load(): Choice {
  try {
    const o = JSON.parse(localStorage.getItem(KEY) ?? '{}') as Partial<Choice>, n = (v: unknown, d: number, hi: number) => (typeof v === 'number' && v > 0 && v <= hi ? v : d);
    const res = Object.fromEntries((Object.keys(RES) as Range[]).map(k => [k, { ohm: n(o.res?.[k]?.ohm, RES[k].ohm, 1e8), watt: n(o.res?.[k]?.watt, RES[k].watt, 1000) }])) as Choice['res'];
    return { way: o.way === 'meter' ? 'meter' : 'type', load: o.load === 'eload' || o.load === 'none' ? o.load : 'res', res, loadWatt: n(o.loadWatt, FIRST_CHOICE.loadWatt, 2000), midLoad: o.midLoad !== false, steps: STEPS.map(s => s.id) };
  } catch { return FIRST_CHOICE; }
}
export const choice = signal<Choice>(load());
export function setChoice(c: Partial<Choice>) { choice.value = { ...choice.peek(), ...c }; try { localStorage.setItem(KEY, JSON.stringify(choice.peek())); } catch { /* this session only */ } }

/** The calibration from before, as the file holds it. */
export function keepOld(text: string) { try { localStorage.setItem(OLD, text); } catch { /* the file is saved too */ } }

export const newGuide = () => new Guide(async line => { const l = link.peek(); if (!l) throw new Error('No instrument.'); return l.scpi(line); });
