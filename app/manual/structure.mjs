// The order of the manual. Every key is a chapter of content/*.md. Part and chapter numbers follow from here.
export const FRONT = ['start', 'quick'];
export const PARTS = [
  { id: 'p1', roman: 'I', title: 'Learn', tab: 'Learn', blurb: 'From the box to a battery life figure. The tutorials take about ten minutes each and work with the demo signal, so you can start without a unit.',
    chapters: ['products', 'setup', 't-first', 't-sleep', 't-board', 't-record', 't-trigger', 'concepts', 'tour'] },
  { id: 'p2', roman: 'II', title: 'How do I...?', tab: 'How do I', blurb: 'One goal at a time. Find your task in the list, follow the steps, and use the table under it when something does not match.',
    chapters: ['tasks', 'do-output', 'do-measure', 'do-record', 'do-analyse', 'do-logic', 'do-automate', 'do-window'] },
  { id: 'p3', roman: 'III', title: 'Fix a problem', tab: 'Fix it', blurb: 'Start from what you see. Every fault and every message has a row that says what it means and what to do.',
    chapters: ['trouble', 'faults', 'messages'] },
  { id: 'p4', roman: 'IV', title: 'Quick reference', tab: 'Quick ref', blurb: 'What you look up most, on a few pages.',
    chapters: ['card', 'keys', 'glossary'] },
  { id: 'p5', roman: 'V', title: 'The window', tab: 'Window', reference: true, blurb: 'Every menu, bar, panel and tab, from top to bottom.',
    chapters: ['menus', 'bar', 'plot', 'left', 'right', 'analyze', 'capture', 'logic', 'log', 'status', 'layout', 'phone'] },
  { id: 'p6', roman: 'VI', title: 'Tools and dialogs', tab: 'Tools', reference: true, blurb: 'What opens in a tab or a window of its own.',
    chapters: ['sequence', 'sweep', 'bootruns', 'battrun', 'monitor', 'recordings', 'dialogs', 'settings', 'guide'] },
  { id: 'p7', roman: 'VII', title: 'The unit', tab: 'Unit', reference: true, blurb: 'The hardware: connectors, power, keys, care, figures, updates and the cases.',
    chapters: ['unit', 'power', 'panel', 'standalone', 'safety', 'specs', 'update', 'cases'] },
  { id: 'p8', roman: 'VIII', title: 'Files and control', tab: 'Control', reference: true, blurb: 'File formats, and every way to drive the unit from a program.',
    chapters: ['files', 'scpi', 'python', 'agents'] },
];
/** Words other instruments use: [the word, what this manual calls it, where]. */
export const SEE = [
  ['ammeter', 'current readout', 'bar#Current'], ['voltmeter', 'voltage readout', 'bar#Voltage'], ['compliance', 'current limit', 'concepts#Constant voltage and constant current'],
  ['tare', 'Zero current', 'concepts#Zero'], ['null', 'Zero current', 'concepts#Zero'], ['offset', 'Zero current', 'concepts#Zero'], ['quiescent current', 'sleep current', 't-sleep'], ['standby current', 'sleep current', 't-sleep'],
  ['Kelvin', 'Remote sense', 'do-output#Correct for the drop in the leads'], ['4-wire', 'Remote sense', 'do-output#Correct for the drop in the leads'], ['inrush', 'Repeat start-up', 'bootruns'],
  ['coulomb counter', 'Totals', 'right#Totals'], ['mAh', 'Charge and energy units', 'settings#Display'], ['oscilloscope', 'Plot', 'plot'], ['logger', 'Record as means', 'do-record#Record for days'],
  ['OCP', 'Over-current trip', 'settings#Protection'], ['OVP', 'Over-voltage trip', 'settings#Protection'], ['foldback', 'Fold back', 'do-output#Choose what happens at the current limit'], ['LXI', 'HiSLIP', 'scpi#Connecting'],
  ['VISA', 'HiSLIP', 'scpi#Connecting'], ['logic analyzer', 'Logic', 'do-logic#Read a bus'], ['external trigger', 'Trigger in', 'do-logic#Start or stop a recording with a pulse'], ['pulse width', 'Point at a line', 'do-logic#Measure the length of a pulse'], ['FFT', 'Spectrum', 'analyze#Spectrum'], ['CCDF', 'Time above', 'analyze#Histogram'], ['burden voltage', 'Ranges', 'concepts#Three ranges'],
  ['dark mode', 'Theme', 'do-window#Change the look'], ['reset', 'Factory reset', 'settings#System'], ['IP address', 'Network', 'settings#Network'], ['electronic load', 'Source only', 'specs#Output'], ['shortcut', 'Keys', 'keys'],
  ['firmware', 'Update and recovery', 'update'], ['bootloader', 'Over USB', 'update#Over USB, when the network is not there'], ['barrel jack', 'DC input', 'unit#Connectors'], ['charger', 'Power', 'power#Pick a USB-C charger'], ['sleeping board', 'Sleeping board', 't-board'],
];
