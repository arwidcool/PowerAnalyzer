// What "Show me" in the guide points at. sel: the first one on screen wins. pane and tab: brought up before. menu: opened when none is there.
export const SHOWS = {
  connect: { sel: ['.menu .drop [data-cmd="unit.connect"]'], menu: 'Instrument' },
  voltage: { sel: ['.ibar .setbtn[aria-label="Set voltage"]', '.setbtn[aria-label="Set voltage"]', '.dfld'] },
  record: { sel: ['.recgrp', '.recchip', '.ph-rec-btn'], menu: 'File' },
  ranges: { sel: ['.rngb', '.ph-range'], menu: 'Instrument' },
  zero: { sel: ['.zero-big'], menu: 'Instrument' },
  trigger: { sel: ['.trigdock'], pane: 'dock', tab: 'Trigger', menu: 'Tools' },
  recordings: { sel: ['.side .selp', '.selp'], pane: 'side', tab: 'Recordings' },
  battery: { sel: ['.side .battp', '.battp'], pane: 'side', tab: 'Battery' },
  pulses: { sel: ['.pulses.pside'], pane: 'side', tab: 'Pulses' },
  math: { sel: ['.lab-math'], pane: 'dock', tab: 'Math' },
  checks: { sel: ['.dockbody .checks'], pane: 'dock', tab: 'Checks' },
  logic: { sel: ['.lgwrap'], pane: 'dock', tab: 'Logic' },
};
