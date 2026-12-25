// The guide's topics (screen 78). Facts from the app itself: ranges and limits (state/unit.ts), zero (state/zero.ts),
// trigger (state/trigger.ts), battery life (state/selmath.ts). `sel` are the real controls, first one on screen wins.
// `menu` is shown when none of them is on screen.
export interface Topic {
  id: string; title: string; text: string[]; bars?: [string, number, string][];
  pane?: 'side' | 'Trigger'; sel: string[]; menu?: { name: string; cmd: string };
}
export const TOPICS: Topic[] = [
  { id: 'connect', title: 'Connect the unit', text: ['Open the Instrument menu and choose Connect. Pick a unit or type its address.', 'View only shows the readings. It never changes a setting.'],
    sel: [], menu: { name: 'Instrument', cmd: 'unit.connect' } },
  { id: 'voltage', title: 'Set the voltage', text: ['Set the current limit first, up to 3 A. Then set the voltage, 0 to 15 V.', 'Type a value and press Set. The output switches with its own button.'],
    sel: ['.ibar .setbtn[data-set="V"]', '.setbtn[data-set="V"]', '.dfld'] },
  { id: 'ranges', title: 'Current ranges', text: ['The unit picks the finest range that fits. The lit one measures now.', 'Click a range to keep it. Click Auto to let the unit choose again.'],
    bars: [['LOW', 20, 'up to 400 µA'], ['MID', 52, 'up to 20 mA'], ['HIGH', 100, 'up to 3 A']], sel: ['.rngb'], menu: { name: 'Instrument', cmd: 'range.auto' } },
  { id: 'zero', title: 'Zero current', text: ['Output off: every range is zeroed. This takes about 2 s.', 'Output on: the current shown now becomes 0. This is not saved.'],
    sel: ['.zero-big'], menu: { name: 'Instrument', cmd: 'unit.zero' } },
  { id: 'record', title: 'Record', text: ['Press Record, then Stop. Timed stops by itself.', 'All 400,000 samples per second are kept. The recording opens in its own tab.'],
    sel: ['.recgrp', '.recchip'], menu: { name: 'File', cmd: 'rec.toggle' } },
  { id: 'trigger', title: 'Trigger', text: ['Catches the moment the current, voltage or power crosses a level.', 'Set the source, the edge and the level, then press Arm. Each catch opens in its own tab.'],
    pane: 'Trigger', sel: ['.trigdock'], menu: { name: 'Tools', cmd: 'tools.trigger' } },
  { id: 'compare', title: 'Compare runs', text: ['Open two or more recordings. Drag over the part to compare, then press Recordings.', 'Change is the charge against the recording on screen.'],
    pane: 'side', sel: ['.selp h2 .seg', '.selp'] },
  { id: 'battery', title: 'Battery life', text: ['Type the capacity. Drag over an active part of the plot and press From selection, then do the same for sleep.', 'Self discharge and margin shorten the result.'],
    pane: 'side', sel: ['.battp'] },
];
