// The order of the two hardware manuals and the lists they take from the code. The texts are in content-hw.
import { inline, tbl } from './lib.mjs';
import { FAULTS } from './gen.mjs';

const FRONT = ['hwstart', 'hwsafety'];
const PARTS = full => [
  { id: 'p1', roman: 'I', title: 'Get started', tab: 'Start', blurb: 'What is on the unit, what you need beside it, and the first power-on.', chapters: ['look', 'need', 'install'] },
  { id: 'p2', roman: 'II', title: 'Connect', tab: 'Connect', blurb: 'Every connector, contact by contact, and how to wire a device so that the figures are right.', chapters: ['contacts', 'device', 'signals', 'host'] },
  { id: 'p3', roman: 'III', title: 'Operate', tab: 'Operate', blurb: full ? 'The keys, the knob and the lights, how far the output goes, and how it behaves.' : 'How to use the unit from a computer, how far the output goes, and how it behaves.', chapters: ['controls', 'area', 'output', 'measuring'] },
  { id: 'p4', roman: 'IV', title: 'Protection and faults', tab: 'Faults', blurb: 'What protects your device and the unit, what each fault means, and what to do.', chapters: ['protect', 'faultlist', 'trouble'] },
  { id: 'p5', roman: 'V', title: 'Specifications and theory', tab: 'Specs', blurb: 'The figures with their conditions, the way the unit works inside, and its size.', chapters: ['specs', 'theory', 'size'] },
  { id: 'p6', roman: 'VI', title: 'Care and service', tab: 'Service', blurb: 'Check the unit against a multimeter, calibrate it, keep it clean, open it, build it and find the parts.', chapters: ['check', 'cal', 'care', 'build', 'parts'] },
];
const SEE = full => [
  ['ammeter', 'Measuring', 'measuring'], ['compliance', 'At the current limit', 'output#At the current limit'], ['Kelvin', 'Four wires', 'device#Four wires'], ['4-wire', 'Four wires', 'device#Four wires'], ['remote sense', 'Four wires', 'device#Four wires'],
  ['2-wire', 'Two wires', 'device#Two wires'], ['guard', 'Small currents', 'device#Small currents'], ['voltage drop', 'Drop in the leads', 'device#Drop in the leads'], ['OVP', 'Over-voltage trip', 'protect#The protections'], ['OCP', 'Over-current trip', 'protect#The protections'],
  ['foldback', 'Fold back', 'output#At the current limit'], ['bleeder', 'Discharge', 'output#Discharge'], ['sink', 'What the output cannot do', 'area#What the output cannot do'], ['electronic load', 'What the output cannot do', 'area#What the output cannot do'], ['quadrant', 'Operating area', 'area#Operating area'],
  ['SOA', 'Operating area', 'area#Operating area'], ['LDO power limit', 'Heat at low voltage', 'area#Heat at low voltage'], ['inrush', 'Capacitors in the device', 'output#Capacitors in the device'], ['burden voltage', 'Ranges', 'measuring#Ranges'],
  ['self-test', 'Start checks', 'install#Start checks'], ['verification', 'Performance check', 'check'], ['adjustment', 'Calibration', 'cal'], ['block diagram', 'How it works', 'theory'], ['pinout', 'Connectors and contacts', 'contacts'],
  ['replaceable parts', 'Parts', 'parts'], ['charger', 'Choose a supply', 'install#Choose a supply'], ['LAN', 'Ethernet', 'host#Ethernet'], ['RJ45', 'Ethernet', 'host#Ethernet'], ['ground', 'Not isolated', 'hwsafety#Not isolated'],
  ...(full ? [['mains', 'Switch on from the mains', 'install#Switch on from the mains'], ['24 V module', 'Mains inlet and module', 'build#Mains inlet and module'], ['power cord', 'Mains supply', 'hwsafety#Mains supply'], ['encoder', 'Knob', 'controls#Knob'], ['buzzer', 'Sound', 'controls#Sound'], ['RTC', 'Clock cell', 'care#Clock cell']] : []),
];
/** The faults of the firmware, from the same list as the user manual (manual.test.mjs holds it against the code). */
const NO_PANEL = new Set([37, 50, 55]);
const FULL = { 46: 'Use another charger, or the mains', 36: 'Check the cables. On USB-C, use a stronger charger' };
const SOLO = { 46: 'Use another charger', 56: 'Take the power away for 30 s', 38: 'Take the power away, put the card in, start again' };
const faults = (full, off) => () => tbl(['Code', 'Fault', 'Cause', 'What to do'], FAULTS.filter(f => f[2] === off && (full || !NO_PANEL.has(f[0]))).sort((a, b) => a[0] - b[0]).map(f => [String(f[0]), `<b>${inline(f[1])}</b>`, inline(f[3]), inline((full ? FULL : SOLO)[f[0]] ?? f[4])]), 'codes');
const URL = 'https://github.com/arwidcool/PowerAnalyzer/blob/main/docs/manuals/';
const book = full => ({ PARTS: PARTS(full), FRONT, SEE: SEE(full), gen: {
  'faults-off': faults(full, 1), 'faults-on': faults(full, 0),
  manuals: () => `<p class="seealso"><span class="lbl">Other manuals</span><a class="xref" href="${URL}PowerAnalyzer-User-Manual.pdf">PowerAnalyzer User Manual</a>: the app, recording and battery life. <a class="xref" href="${URL}PowerAnalyzer-Programming-Manual.pdf">PowerAnalyzer Programming Manual</a>: SCPI, Python and the sample stream.</p>`,
} });
export const full = book(true), solo = book(false);
