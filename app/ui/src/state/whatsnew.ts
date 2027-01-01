// What's new per version (screen 79). Newest first. One entry per release: add it with the version's number.
import { newer } from '../update/state.ts';
/** `tag`: a control that is new, or one that moved. Its line says where it is. */
export interface News { version: string; items: { title: string; line: string; desktop?: string; tag?: 'New' | 'Moved' }[] }
export const NEWS: News[] = [
  { version: '0.2.3', items: [
    { title: 'Calibration', line: 'A power cut while it is saved leaves the old one or the new one, never a mix.' },
    { title: 'Guided calibration', line: 'Closing the window always leaves the output off. A slip at the first voltages is asked about.' },
    { title: 'Front panel update', line: 'One that did not begin leaves the panel as it was.' },
    { title: 'Display', line: 'A screenshot no longer freezes it.' },
    { title: 'Long measurements', line: 'Statistics say which time they cover. Lost samples are counted as the samples beside them.' },
  ] },
  { version: '0.2.2', items: [
    { tag: 'New', title: 'Guided calibration', line: 'Calibrate with any multimeter, step by step, with a picture of every wire.' },
    { title: 'Output start', line: 'A lower voltage set while the output starts is taken at once.' },
    { title: 'Remote sense', line: 'Each start measures the wires anew. Other wires no longer get too much voltage.' },
    { title: 'Current limit', line: 'A small limit holds its value after a change, also at low voltage.' },
    { title: 'Updates', line: 'The firmware before stays kept until the new one is confirmed.' },
    { title: 'Recordings', line: 'Timed ones hold their whole time. Long ones no longer fill the memory.' },
  ] },
  { version: '0.2.1', items: [
    { title: 'Device limits', line: 'A trigger pulse or a waiting sequence no longer passes them.' },
    { title: 'Protections', line: 'The short guard and the power limit see currents over 4.3 A.' },
    { title: 'Over-current trip', line: 'The unit\'s own capacitor no longer trips it.' },
    { title: 'Remote sense', line: 'Right sooner after it is switched on. Far less overshoot.' },
    { title: 'Front panel update', line: 'Firmware that crashes is not kept.' },
    { title: 'Recordings', line: 'Lost samples are counted right. Many marks no longer stop the saving.' },
  ] },
  { version: '0.2.0', items: [
    { title: 'First stable release', line: 'For the web app, the main board and the front panel.' },
  ] },
  { version: '0.1.83', items: [
    { title: 'Front panel update', line: 'New firmware is checked. If it does not start, the old one comes back.' },
    { title: 'No front panel', line: 'The main board updates without one.' },
  ] },
  { version: '0.1.82', items: [
    { title: 'Small currents', line: 'LOW shows 5 nA steps, on the unit too.' },
    { title: 'Logic port', line: 'The Logic tab shows the port as it looks on the unit.' },
  ] },
  { version: '0.1.81', items: [
    { title: 'Range changes', line: 'Much smaller current peaks, and every reading is drawn.' },
  ] },
  { version: '0.1.80', items: [
    { title: 'Voltage steps', line: 'Smaller current peaks in 10 mV steps up, most at 14.8 V.' },
  ] },
  { version: '0.1.79', items: [
    { title: 'Voltage steps', line: 'Smaller current peaks in 10 mV steps up and in falls.' },
  ] },
  { version: '0.1.78', items: [
    { title: 'Voltage steps', line: 'The unit\'s own capacitor hardly shows as current any more.' },
    { title: 'Pulses', line: 'Overlay draws every sample on the live page too.' },
    { title: 'Pulse shares', line: 'Stay right when current flows back between pulses.' },
  ] },
  { version: '0.1.77', items: [
    { title: 'Small windows', line: 'No panel covers the plot any more.' },
    { title: 'Lost samples', line: 'Time without the unit, as in a restart, no longer counts.' },
    { title: 'Settings', line: 'A trip that is not set reads 0 here too.' },
  ] },
  { version: '0.1.76', items: [
    { title: 'Resets', line: 'Each figure resets by itself. Click it or its arrow.', tag: 'New' },
    { title: 'Reset all', line: 'In Statistics, in Totals and under Analysis.' },
    { title: 'Logic', line: 'One button reads a bus. The text stands under its signal.', tag: 'New' },
    { title: 'Logic lines', line: 'Point at a line: level, width, period, frequency.', tag: 'New' },
    { title: 'Trigger', line: 'Shows what it waits for and what fired last.' },
    { title: 'Trigger port', line: 'Now called In/Out, with a picture of the pulse.', tag: 'Moved' },
    { title: 'Texts and panels', line: 'Cut and overlapping parts repaired in 20 places.' },
  ] },
  { version: '0.1.75', items: [
    { title: 'Logic Send', line: 'Both: hex on one line. Click it for all bytes.' },
    { title: 'Settings', line: 'Record for up to 20 days with means.' },
    { title: 'Recordings', line: 'The table fits a narrow panel.' },
  ] },
  { version: '0.1.74', items: [
    { title: 'Plot', line: '100 kSPS keeps its peaks while you zoom.' },
  ] },
  { version: '0.1.73', items: [
    { title: 'Plot', line: '100 kSPS shows at once. The scale stays still.' },
    { title: 'Logic Send', line: 'Text and Hex columns with a divider. Line breaks are shown.', tag: 'New' },
    { title: 'Link', line: 'Shows USB or Ethernet.' },
  ] },
  { version: '0.1.72', items: [
    { title: 'Plot', line: 'A lower sample rate shows only its own samples at every zoom.' },
    { title: 'Load only', line: 'Current without the capacitors on the output. Under Tracks.', tag: 'New' },
  ] },
  { version: '0.1.71', items: [
    { title: 'Range changes', line: 'No false peaks from LOW to MID with a device that has large capacitors.' },
  ] },
  { version: '0.1.70', items: [
    { title: 'Range changes', line: 'Fewer peaks from LOW to MID with a load.' },
  ] },
  { version: '0.1.69', items: [
    { title: 'Range changes', line: 'No false peaks between LOW and MID at small currents.' },
  ] },
  { version: '0.1.68', items: [
    { title: 'Range changes', line: 'Peaks between LOW and MID taken off with nothing connected too.' },
  ] },
  { version: '0.1.67', items: [
    { title: 'Range changes', line: 'At a steady voltage LOW and MID show the current as measured.' },
  ] },
  { version: '0.1.66', items: [
    { title: 'Range changes', line: 'Peaks between LOW and MID taken off every single sample.' },
  ] },
  { version: '0.1.65', items: [
    { title: 'Range changes', line: 'Smaller peaks between LOW and MID, single samples too.' },
  ] },
  { version: '0.1.64', items: [
    { title: 'OVP and OCP', line: 'Beside Voltage and Current, with three decimals.' },
  ] },
  { version: '0.1.63', items: [
    { title: 'Range changes', line: 'Peaks between LOW and MID are taken off the current.' },
    { title: 'Export', line: 'Corrected current, on or off.', tag: 'New' },
    { title: 'OVP and OCP', line: 'The set trips beside Set and Limit.', tag: 'New' },
  ] },
  { version: '0.1.62', items: [
    { title: 'Logic in the plot', line: 'Each bus has its own rows. On or off: Logic, In plot.' },
    { title: 'Saved commands', line: 'Repeat all sends them in turn: Logic, Send.', tag: 'New' },
  ] },
  { version: '0.1.61', items: [
    { title: 'Logic in the plot', line: 'UART, I2C and SPI bytes under the traces, at their time. On or off: Tracks.', tag: 'New' },
  ] },
  { version: '0.1.60', items: [
    { title: 'Logic port', line: '264 bytes a transfer. UART to 12.5 Mbaud, SPI to 50 MHz, I2C to 1 MHz.' },
    { title: 'Stuck I2C bus', line: 'Freed by itself, or by hand: Logic, Send, Free the bus.', tag: 'New' },
  ] },
  { version: '0.1.59', items: [
    { title: 'Logic port', line: 'Sends and receives UART, I2C and SPI: Logic, Send.', tag: 'New' },
    { title: 'Logic lines', line: 'D0 to D7 as outputs, with pulses: Logic, Lines.', tag: 'New' },
  ] },
  { version: '0.1.58', items: [
    { title: 'Export', line: 'CSV with every sample works for long recordings too.' },
    { title: 'New project', line: 'Asks first when the recordings are too large for Undo.' },
    { title: 'Output relay', line: 'The Instrument menu sets it back to Auto.' },
  ] },
  { version: '0.1.57', items: [
    { title: 'Firmware update', line: 'Update is there again when a second file is chosen.' },
  ] },
  { version: '0.1.56', items: [
    { title: 'Relays', line: 'The marks in the plot keep their place while it scrolls.' },
  ] },
  { version: '0.1.55', items: [
    { title: 'Plot', line: 'Fine lines instead of blocks when zoomed in.' },
    { title: 'Display', line: 'The frame of the knob goes away after 5 s. Turn or push to see it.' },
  ] },
  { version: '0.1.54', items: [
    { title: 'Not measured', line: 'The line goes on over it. Marks: View, Tracks.', tag: 'Moved' },
  ] },
  { version: '0.1.53', items: [
    { title: 'Range strip', line: 'Shows the range of every sample when zoomed in.' },
  ] },
  { version: '0.1.52', items: [
    { title: 'Plot', line: 'No more short holes while the voltage falls.' },
  ] },
  { version: '0.1.51', items: [
    { title: 'Relay marks', line: 'Their names show only where there is room. Zoom in to read them.' },
  ] },
  { version: '0.1.50', items: [
    { title: 'Firmware update', line: 'Only boards with a different version are ticked.' },
  ] },
  { version: '0.1.49', items: [
    { title: 'Firmware update', line: 'The front panel shows its full version.' },
  ] },
  { version: '0.1.48', items: [
    { title: 'Firmware update', line: 'The bar shows the real percent of each step.' },
  ] },
  { version: '0.1.46', items: [
    { title: 'Battery', line: 'The unit has the same batteries and curve as the app.' },
    { title: 'Plot', line: 'Drawn by the graphics card.' },
  ] },
  { version: '0.1.45', items: [
    { title: 'USB address', line: 'Settings, Network shows the USB and the Ethernet cable, each with its address.' },
    { title: 'Name', line: 'The name shown is this unit\'s own.' },
  ] },
  { version: '0.1.44', items: [
    { title: 'Plot', line: 'No flicker while it moves.' },
  ] },
  { version: '0.1.43', items: [
    { title: 'Plot', line: 'No value on dips under zero.' },
    { title: 'Brightness', line: 'Even at every zoom and rate.' },
  ] },
  { version: '0.1.42', items: [
    { title: 'Pulses', line: 'Pulses at uneven times are counted one by one.' },
    { title: 'Smooth plot', line: 'No stalls with thousands of pulses in view.' },
  ] },
  { version: '0.1.41', items: [
    { title: 'Pulses', line: 'Pulses that follow each other are one type, at any level.' },
    { title: 'Smooth plot', line: 'Also with thousands of pulses in view.' },
  ] },
  { version: '0.1.40', items: [
    { tag: 'Moved', title: 'Trigger port', line: 'Now in the left panel, tab Port.' },
    { tag: 'New', title: 'Trigger port in', line: 'Can also set a voltage or zero the totals, several at once.' },
    { title: 'Tabs', line: 'Every tab is a box.' },
  ] },
  { version: '0.1.39', items: [
    { title: 'Pulses', line: 'Noise at rest is no pulse. The smallest one found is about 9 µA.' },
  ] },
  { version: '0.1.38', items: [
    { tag: 'New', title: 'Trigger port in', line: 'A pulse starts a capture, a recording, the output or a sequence.' },
    { tag: 'New', title: 'Trigger port out', line: 'Choose what sends the pulse.' },
    { title: 'Pulses', line: 'The unit at rest, switching or changing voltage is no pulse.' },
    { title: 'Layout', line: 'Yours is now called Default.' },
  ] },
  { version: '0.1.37', items: [
    { title: 'Voltage goes up', line: 'No more spikes of 2 to 4 mA from the unit itself.' },
    { title: 'Pulses', line: 'Noise is no pulse.' },
    { title: 'Plot', line: 'No shimmer at any browser zoom.' },
  ] },
  { version: '0.1.36', items: [
    { tag: 'New', title: 'Guide', line: 'Point at anything and press F1.' },
    { tag: 'Moved', title: 'Keyboard shortcuts', line: 'Now on ?.' },
  ] },
  { version: '0.1.35', items: [
    { tag: 'Moved', title: 'Side panels', line: 'Tabs now, two sets on each side. Drag the line between them.' },
    { tag: 'Moved', title: 'Protection', line: 'Left, tab Limits. Output relays are in Output.' },
    { tag: 'New', title: 'Pulses on the right', line: 'A card for each pulse type. The table stays below.' },
    { tag: 'Moved', title: 'Active and Sleep', line: 'Right, a tab of its own.' },
    { tag: 'Moved', title: 'Bottom tabs', line: 'In groups: Analyse, Capture, Logic, Log.' },
  ] },
  { version: '0.1.34', items: [
    { tag: 'Moved', title: 'Auto scale', line: 'Fits everything on screen. Peaks, over the graph, has the other ways.' },
  ] },
  { version: '0.1.32', items: [
    { tag: 'New', title: 'Start and end voltage', line: 'On the selection card, with the average.' },
  ] },
  { version: '0.1.31', items: [
    { tag: 'New', title: 'Phone layout', line: 'Open the page on a phone.' },
  ] },
  { version: '0.1.30', items: [
    { tag: 'Moved', title: 'Battery life', line: 'One panel in the right pane, with where the charge goes.' },
    { tag: 'Moved', title: 'Record', line: 'Only at the top right, or F5.' },
    { tag: 'Moved', title: 'Input voltage', line: 'Status bar.' },
    { tag: 'Moved', title: 'Range changes in the Log', line: 'Off at the start. Turn on Range in the Log tab.' },
    { tag: 'New', title: 'Peaks', line: 'Values on peaks above the scale. Labels, Windows or In scale, over the graph.' },
    { tag: 'New', title: 'Arrange', line: 'Layout in the menu bar. Drag sections and tabs.' },
    { tag: 'New', title: 'Repeat start-up', line: 'Capture menu. Starts the device many times and marks the odd run.' },
    { tag: 'New', title: 'Layouts', line: 'Menu bar, beside Layout. Bench, Battery and more.' },
    { tag: 'New', title: 'Two bottom panels', line: 'The button at the right of the bottom tabs.' },
    { tag: 'New', title: 'Panels in own windows', line: 'The button in each panel head.' },
    { tag: 'New', title: 'Marks tab', line: 'Bottom panel, beside Pulses. Figures between marks.' },
    { tag: 'New', title: 'Record from power-on', line: 'The arrow beside Record.' },
    { tag: 'New', title: 'Previous view', line: 'Backspace, or the View menu.' },
    { tag: 'New', title: 'Sleep current', line: 'Beside the big current figure.' },
    { tag: 'New', title: 'Pulse figures', line: 'Point at a pulse. The Pulses tab has the mean too.' },
    { tag: 'New', title: 'Compare', line: 'Right-click a recording tab.' },
    { tag: 'New', title: 'Change against references', line: 'Right pane: peak, charge, energy, length.' },
    { tag: 'New', title: 'Copy for issue', line: 'On the selection card.' },
    { tag: 'New', title: 'Copy as Python', line: 'Console tab.' },
    { tag: 'New', title: 'Progress and Cancel', line: 'Opening, crop, downsample and CSV export.' },
    { tag: 'New', title: 'Why the link failed', line: 'Bar over the graph.' },
  ] },
  { version: '0.1.0', items: [
    { title: 'Record starts at once', line: 'Saved to Downloads when you stop.', desktop: 'Saved while it runs.' },
    { title: 'Keep last 30 s', line: 'Opens what you just saw in a tab.' },
    { title: 'Graph and controls in own windows', line: 'Press Detach.' },
    { title: 'Average under every figure', line: 'For the shown part.' },
    { title: 'Smoother live plot', line: 'The trace moves evenly.' },
  ] },
];
/** The entries this app has, never one of a later version. */
export const upTo = (app: string, news = NEWS) => news.filter(n => !newer(n.version, app));
/** What to show at the start. `seen`: the version that last ran here, null when none was noted. */
export function toShow(app: string, seen: string | null, first: boolean, news = NEWS): News[] {
  if (seen === null) return first ? [] : upTo(app, news).slice(0, 1);
  return newer(app, seen) ? upTo(app, news).filter(n => newer(n.version, seen)) : [];
}
export interface Mem { seen: string | null; show: boolean }
export function readMem(json: string | null): Mem {
  try { const v = JSON.parse(json || '{}'); return { seen: typeof v?.seen === 'string' ? v.seen : null, show: v?.show !== false }; } catch { return { seen: null, show: true }; }
}
