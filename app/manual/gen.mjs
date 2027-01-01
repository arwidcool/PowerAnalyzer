// Parts of the manual made from lists: the menus and keys (commands.json, written by capture.mjs from the running app), the
// task index, the faults, the messages, the SCPI commands and the glossary. A line of content/*.md says "%gen name".
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { here, inline, k, tbl, chaptersOf } from './lib.mjs';

export const commands = JSON.parse(readFileSync(path.join(here, 'commands.json'), 'utf8'));
/** What each command does, one line. A command without a line stops the build. */
export const DOES = {
  'proj.new': 'Closes every recording and starts empty. **Undo** brings them back', 'proj.open': 'Opens a `.paproj` file', 'proj.recent': 'The last eight projects', 'proj.save': 'Saves recordings, notes, layout and settings together', 'proj.saveas': 'The same under another name',
  'file.open': 'Opens a `.pacap` file in a tab', 'rec.toggle': 'Starts or stops a recording', 'rec.powerOn': 'Records, then switches the output on', 'file.close': 'Closes the tab', 'file.export': 'Saves the recording as raw samples, CSV or report', 'app.quit': 'Closes the app. Desktop app only',
  'edit.undo': 'Takes back the last change in the app', 'edit.redo': 'Does it again', 'edit.history': 'Lists the steps', 'edit.copyReadings': 'Voltage, current and power as text', 'edit.deleteSel': 'Removes the selection picked', 'edit.clearSels': 'Removes all selections of this tab', 'mark.add': 'A note under the pointer',
  'view.live': 'Follows the present', 'view.win.0.2': 'Window of 200 ms', 'view.win.2': 'Window of 2 s', 'view.win.20': 'Window of 20 s', 'view.win.600': 'Window of 10 min', 'view.logI': 'Current in decades', 'view.fitY': 'Every track fits its values', 'view.hold': 'Holds the plot. Measuring goes on', 'view.back': 'The view before the last zoom or move',
  'view.read.A': 'A slim toolbar and one line of figures', 'view.read.B': 'The figures at the left', 'view.read.C': 'The wide bar', 'view.lib': 'Shows or hides the left pane', 'view.side': 'Shows or hides the right pane', 'view.dock': 'Shows or hides the bottom panel', 'view.mini': 'The left pane as a narrow strip', 'view.nextPane': 'Moves the keyboard to the next pane', 'view.resetLayout': 'The layout the app starts with', 'view.resetSizes': 'The sizes the app starts with',
  'theme.dark': 'Near black', 'theme.graphite': 'Dark grey', 'theme.slate': 'Dark blue grey', 'theme.gray': 'Light grey', 'theme.light': 'White', 'theme.next': 'The next of the five', 'ui.size': 'Larger or smaller. Desktop app only',
  'view.track.I': 'Shows or hides the current', 'view.track.V': 'Shows or hides the voltage', 'view.track.P': 'Shows or hides the power', 'view.track.logic': 'Shows or hides the bytes of the logic port', 'view.track.own': 'Marks where the unit\'s own capacitor charged', 'view.track.relays': 'Marks where a relay switched', 'view.track.gaps': 'Marks range changes and checks of the unit', 'view.track.D': 'Shows or hides the logic lines',
  'view.notices': 'Every message again', 'view.plotOut': 'The plot in a window of its own', 'view.barOut': 'The instrument bar in a window of its own', 'view.libOut': 'The left pane in a window of its own', 'view.sideOut': 'The right pane in a window of its own', 'view.dockOut': 'The bottom panel in a window of its own', 'view.monitor': 'Large figures in a small window', 'view.full': 'The whole screen', palette: 'Finds any command by its name',
  'plot.clock': 'Time of day on the axis', 'plot.snap': 'Cursors and edges jump to steps of the current', 'plot.left': 'Moves the plot back', 'plot.right': 'Moves it on', 'plot.zoomIn': 'Half the time', 'plot.zoomOut': 'Twice the time', 'plot.prev': 'The mark, trigger, range change or fault before', 'plot.next': 'The next one',
  'unit.connect': 'Chooses a unit', 'unit.disconnect': 'Ends the connection. The output stays as it is', 'unit.output': 'Switches the output off at once', 'unit.zero': 'Zeroes all ranges, or with the output on what flows now', 'unit.curcal': 'Sets the zero at every voltage, 4 minutes', 'unit.dischargeNow': 'Pulls the output to 0 V',
  'relay.output': 'Connects the output posts', 'relay.chargeFirst': 'Connects once the unit\'s own capacitor is charged', 'relay.discharge': 'Puts a load across the output', 'relay.autoDischarge': 'Discharges at every switch-off', 'range.auto': 'The unit picks the range', 'range.low': 'Keeps Low', 'range.mid': 'Keeps Mid', 'range.high': 'Keeps High',
  'unit.calibrate': 'Compares the unit with a meter', 'unit.selfTest': 'Says whether the unit passed its checks at the start', 'unit.firmware': 'Installs firmware', settings: 'All settings',
  'cap.record': 'Starts or stops a recording', 'cap.timed': 'A recording ends by itself', 'cap.manual': 'A recording ends when you stop it', 'cap.every': 'Saves every sample', 'cap.means10k': 'Saves 10,000 means a second', 'cap.means1k': 'Saves 1000 means a second', 'cap.means100': 'Saves 100 means a second',
  'trig.arm': 'Starts or stops waiting', 'trig.single': 'Waits for one', 'trig.settings': 'Opens the Trigger tab', 'trig.history': 'Opens the Captures tab', 'cap.sequence': 'Plays a plan of voltages', 'cap.sweep': 'Current at each voltage', 'cap.boot': 'Starts the device many times',
  'ana.whole': 'Shows all of the recording', 'ana.zoomAB': 'Fills the plot from A to B', 'ana.battery': 'Opens the battery life', 'ana.hist': 'How often each current occurs', 'ana.report': 'A page with all figures', 'ana.math': 'Traces from formulas', 'ana.measure': 'Automatic figures', 'ana.spectrum': 'Frequencies in the signal', 'reset.all': 'Starts every figure again', 'reset.v': 'Voltage average, lowest and highest', 'reset.a': 'Current average, lowest and highest', 'reset.p': 'Power average, lowest, highest and largest', 'reset.stats': 'The figures of **Statistics**', 'edit.resetTotals': 'Charge, energy, mean current and run time', 'rec.info': 'Length, unit, settings and note', 'rec.crop': 'A new recording of the selection', 'rec.down': 'A smaller copy', 'rec.rename': 'Another name',
  'tools.console': 'Type SCPI commands', 'tools.logic': 'The logic lines', 'tools.trigger': 'The trigger', 'tools.hardware': 'What is switched on inside the unit', 'tools.log': 'What happened', 'tools.faults': 'Faults of the unit', 'tools.activity': 'Every message', 'tools.agents': 'Who may connect. Desktop app only', 'tools.settings': 'All settings',
  'help.guide': 'This guide, or what the pointer is on', 'help.keys': 'See and change keys', 'help.palette': 'Finds any command', 'help.news': 'What changed', 'help.update': 'Compares with the newest release', 'help.report': 'Writes a report for you to send', 'help.about': 'Versions',
  'unit.outputOn': 'Switches the output on', 'unit.clearFault': 'Clears a fault', 'cap.keep': 'Keeps the last 30 s as a recording', esc: 'Closes a menu or dialog', 'menu.f10': 'Opens the menus for the arrow keys',
};
const EXTRA = [{ id: 'app.quit', label: 'Exit', hotkey: 'Ctrl+Q', menu: 'File/Exit' }, { id: 'tools.agents', label: 'Agent access...', hotkey: '', menu: 'Tools/Agent access...' }];
const doesOf = id => DOES[id] ?? DOES[id.split('.').slice(0, 2).join('.')];
const all = () => { const l = commands.filter(c => !c.id.startsWith('proj.recent.')); for (const e of EXTRA) if (!l.some(c => c.id === e.id)) l.push(e); return l; };
const name = s => inline(`**${s.replace(/\*/g, '')}**`);
function menuTable(menu) {
  const rows = [];
  for (const c of all().filter(c => c.menu.split('/')[0] === menu && c.label)) {
    const d = doesOf(c.id); if (!d) throw new Error(`manual/gen.mjs: say what the command "${c.id}" does`);
    const p = c.menu.split('/'); rows.push([name(p.length > 2 ? c.label : c.label.replace(/\.\.\.$/, '')) + (p.length > 2 ? ` <span class="dim">in ${p[1]}</span>` : ''), c.hotkey ? k(c.hotkey) : '', inline(d)]);
    if (c.id === 'proj.open') rows.push([name('Open recent'), '', inline(DOES['proj.recent'])]);
  }
  return tbl(['Row', 'Key', 'Does'], rows, 'menu-t');
}
const keysTable = () => tbl(['Key', 'Command', 'Menu'], all().filter(c => c.hotkey).map(c => [k(c.hotkey), c.label.replace(/\.\.\.$/, ''), c.menu.split('/').slice(0, c.menu.split('/').length > 2 ? 2 : 1).join(' › ')]).sort((a, b) => a[2].localeCompare(b[2])), 'keys');

/* ---------- tasks ---------- */
const chapters = () => chaptersOf({});
let tasksOnce;
export const tasks = () => tasksOnce ??= [...chapters().values()].filter(c => c.key.startsWith('do-')).flatMap(c => c.tasks.map(t => ({ ...t, key: c.key, chapter: c.title })));
const taskTable = () => tbl(['To do this', 'Also called', 'In'], [...tasks()].sort((a, b) => a.title.localeCompare(b.title)).map(t => [inline(`<<${t.key}#${t.title}>>`), t.syn.slice(0, 4).join(', '), inline(`<<${t.key}>>`)]), 'tasks-t');

/* ---------- faults ---------- */
/** [code, words, off, what it means, what to do] */
export const FAULTS = [
  [33, 'Over-voltage', 1, 'The output went over the over-voltage trip, or a voltage over it was set', 'Is something else feeding the output? Raise the trip if the device may have more'],
  [35, 'Over-current', 1, 'The current stayed over the limit or the over-current trip', 'Look for a short. If the device needs it, raise the limit, or turn off **Short guard** for a slow start'],
  [58, 'Off at the limit', 1, '**At the limit** is set to **Turn off**, and the current stayed at the limit', 'Raise the limit or the time. The output can go on without clearing'],
  [36, 'Supply drop', 1, 'The supply of the unit fell under 17 V', 'Check the plug. Use a stronger supply'],
  [46, 'USB-C power refused', 1, 'The charger has no 21 or 20 V at 3 A', 'Use another charger or the DC input'],
  [47, 'USB-C power lost', 1, 'The charger took its voltage back', 'Unplug it, wait 5 s, plug it in. Use another one if it comes again'],
  [54, 'Charge pump', 1, 'An inner supply failed', 'Restart the unit. If it comes again, it needs repair'],
  [59, 'Watchdog', 1, 'The unit was too busy to watch the output, or it restarted by itself', 'Turn the output on again. Report it if it comes back'],
  [39, 'ADC link', 1, 'The converter did not answer', 'Restart the unit'],
  [52, 'Clock lost', 1, 'The clock of the main board stopped', 'Restart the unit'],
  [32, 'Main core lost', 1, 'The measuring part of the unit stopped', 'Restart the unit'],
  [56, 'Disturbed reading', 0, 'An inner supply is not steady. The Low range reads wrong', 'Off with POWER, wait 30 s, on'],
  [34, 'Self-test', 0, 'Two ways to measure the output do not agree', 'Take everything off the output and restart'],
  [37, 'Display core lost', 0, 'The display stopped. The unit measures on', 'Restart the unit'],
  [38, 'Fonts', 0, 'The card is missing or cannot be read', 'Switch off, put the card in, switch on'],
  [40, 'Discharge timeout', 0, 'The output was still over 0.5 V when the time was over', 'Take away what holds it up, or discharge again'],
  [41, 'Sampling', 0, 'Samples were missed and sampling started again', 'Nothing, if it is once. The gap is marked'],
  [42, 'Sense', 0, 'The leads lose more than 1 V. The unit went back to its own posts', 'Use shorter or thicker leads, then turn **Remote sense** on again'],
  [43, 'Supply rails', 0, 'The unit reads its own supply in two ways that do not agree', 'Restart the unit'],
  [44, 'Calibration', 0, 'The calibration was not loaded, or a zero was too far off', 'Restart. If it stays, use **Calibrate current**, then **Calibrate**'],
  [45, 'Settings', 0, 'The settings were not loaded. The defaults are in use', 'Set them again. Import a settings file if you have one'],
  [48, 'USB', 0, 'The USB port failed', 'Use the network. Restart the unit'],
  [49, 'USB link', 0, 'The fast USB link did not start', 'Another cable or port'],
  [50, 'Front panel', 0, 'The keys and the lights do not answer', 'Restart the unit'],
  [51, 'Trigger port', 0, 'Edges at the trigger terminal came too fast', 'Slower edges'],
  [53, 'Ethernet', 0, 'The network part stopped', 'Restart the unit'],
  [55, 'Front panel update', 0, 'The update of the front panel was cut off', 'Start the update again. The panel waits for it'],
  [57, 'Logic port', 0, 'Samples of the logic lines were missed', 'Nothing, if it is once'],
];
const faultTable = off => tbl(['Fault', 'Code', 'Means', 'Do this'], FAULTS.filter(f => f[2] === off).sort((a, b) => a[1].localeCompare(b[1])).map(f => [name(f[1]), String(f[0]), inline(f[3]), inline(f[4])]), 'codes');

/* ---------- messages ---------- */
const MSG = {
  link: [
    ['Link lost. Reconnecting.', 'The network or the unit went away', 'Wait. If it stays, see <<trouble#No connection>>'], ['Connected again.', 'The link is back. The time without it is a gap', ''],
    ['No link to ... Check the address and the cable.', 'Nothing answers there', 'Read the address on the unit'], ['Address not valid. Type an IP address or name.local.', 'A typing error', ''], ['Scan failed', 'The network could not be searched', 'Type the address'],
    ['Another program controls the unit.', 'It connected first', 'Read only until it leaves, or take over when the button is there'], ['Needs the desktop app.', 'A browser may not do this', 'Use the desktop app'], ['No instrument. Connect first.', 'Nothing is connected', '{Instrument > Connect...}'],
    ['No live data. Is the app window minimized?', 'An agent asked while the app was asleep', 'Bring the window up'], ['Window blocked. Allow pop-ups for this page.', 'The browser stopped a window', 'Allow it for this address'], ['Full screen refused by the browser.', 'It needs a click or key first', 'Press [[F11]]'],
  ],
  output: [
    ['Turn the output off first.', 'This is only possible with the output off', ''], ['Set a voltage first.', 'The set voltage is 0 V', ''], ['Out of range: 0 to ...', 'The value is over what is allowed', 'Type one in the range'], ['Not a number: ... Type a value in ...', 'A typing error', 'A number with or without a unit'],
    ['... is above this device\'s ... limit.', 'Over the limit of **Device under test**', 'Lower it, or change the device'], ['Discharge is running. Try again when it ends.', 'It takes up to 10 s', ''], ['Output relay is held open. Set it to Auto.', 'The relay was opened by hand', '**Auto** beside it'], ['A battery is running. Stop it first.', 'The voltage follows the battery', '**Stop battery**'], ['A sequence is running. Stop it first.', 'It sets the voltage', 'Stop it in the editor'], ['The unit is busy. Try again.', 'Two things at once', ''],
    ['Fault cleared. Output stays off.', 'You can switch on again', ''], ['Fault still there', 'The cause is still there', '<<faults>>'], ['Range Low changed to High: over 0.25 A.', 'The unit protected a small range', 'Use **Auto** or **High**'],
    ['Zeroing all ranges.', 'Runs now', ''], ['All ranges zeroed.', 'Done', ''], ['Current zeroed in all ranges. Not saved.', 'What flowed counts as 0', 'Press **Zeroed** to undo'], ['Zero undone.', 'Back to before', ''], ['Not zeroed. Try again.', 'The unit did not take it', 'Wait until the current is steady'], ['Zero stopped', 'Something changed meanwhile', 'Again, with the output off'], ['Zero did not finish.', 'It took over 35 s', 'Take the device off and try again'],
    ['Point at the plot first.', 'The key works where the pointer is', ''], ['No later event.', 'You are at the last one', ''],
  ],
  files: [
    ['Disk write failed. Recording stopped.', 'The disk is full or gone', 'Make room. What was written is kept'], ['Recording not started', 'No place to write', 'Check the folder and the space'], ['Long recording: saved in parts. Allow multiple downloads.', 'The browser asks before each part', 'Allow it'], ['Not crash-safe here', 'This browser keeps no copy while recording', 'Keep recordings short, or use the desktop app'],
    ['Not a PowerAnalyzer recording.', 'Another kind of file', ''], ['Recording header is damaged.', 'The start of the file is broken', 'Take a copy'], ['Part ... missing.', 'A recording in parts was opened without one', 'Choose all parts together'], ['... is from another recording.', 'Parts of two recordings', 'Choose the parts of one'], ['... samples lost', 'They did not arrive. The gap is marked', 'Cable instead of Wi-Fi'],
    ['Select a span first.', 'Crop needs a selection', 'Drag over the part'], ['No raw samples in the span.', 'A recording of means has none', '**Downsample** still works'], ['Raw samples gone. Not snapped.', 'Too long ago', ''], ['No raw samples held.', 'The live samples are kept for some minutes only', 'Record'], ['Not kept', 'There was nothing to keep', ''],
    ['Not a PowerAnalyzer project.', 'Another kind of file', ''], ['Project version not known.', 'From a newer app', 'Update'], ['Project not saved', 'The place cannot be written', 'Another folder'], ['Cloud-synced folder. Save to a local drive.', 'Syncing large files is slow', 'Choose another folder'], ['Access refused.', 'The browser was not allowed to read the file', 'Open it again and allow it'],
    ['Export failed', 'With the reason behind it', ''], ['Copy failed. Select the text and press Ctrl+C.', 'The browser did not allow it', 'By hand'], ['The recording holds several runs.', 'Crop works on one run', 'Select inside one'], ['Note and marks are too long.', 'They do not fit the file', 'Shorten them'], ['200 marks at most.', 'The list is full', 'Delete some'],
  ],
  seq: [
    ['Repeat start-up is running.', 'One plan at a time', 'Stop it'], ['Already recording. The steps go into it.', 'No recordings of their own', ''], ['Stay on refused', 'The unit did not keep the output on', 'Set the voltage by hand'], ['No voltage in the data.', 'The file has no voltage column', 'Time and voltage, two columns'], ['Import failed', 'The file could not be read', 'The reason is behind it'],
    ['Pack is over 15 V.', 'Too many cells in series', 'Fewer cells'], ['Curve read.', 'Your battery curve is ready', ''], ['Saving stopped after 10.', 'A check failed very often', 'Look at the first ones'], ['No sound. Click the page once.', 'The browser allows sound after a click', ''], ['Set the port to Out.', 'The trigger terminal is off', '**Direction**, **Out**'],
    ['Settings imported. Output is off.', 'Done', 'Check them, then switch on'], ['Not a settings file.', 'Another kind of file', ''], ['Newer settings file. Update the app.', 'From a newer app', ''], ['The unit has no ...', 'A setting this unit does not know was left out', ''],
  ],
  math: [
    ['Type a formula.', 'The field is empty', ''], ['Unknown function', 'See the list in <<analyze#Math>>', ''], ['Unknown sign', 'A character it cannot read', ''], ['The formula stops too early.', 'Something is missing at the end', ''], ['Operator missing between ...', 'Write `2 * I`, not `2 I`', ''], ['... cannot be added.', 'Different units, for example volt and ampere', 'Multiply or divide first'], ['... needs a time.', 'A moving window needs its length', '`mean(I, 10 ms)`'], ['Window: 2.5 µs to 10 s.', 'Shorter or longer is not possible', ''], ['lowpass needs a frequency.', '', '`lowpass(I, 100 Hz)`'], ['log10 needs a plain number.', 'Divide by one unit', '`log10(I / 1 A)`'],
    ['Division by zero.', 'The divisor is always 0', ''], ['Name: up to 12 letters and digits.', 'The name is too long or has signs', ''], ['... is taken.', 'Another formula or a function has the name', ''],
  ],
  update: [
    ['Everything is up to date.', 'Nothing newer', ''], ['GitHub not reachable.', 'No internet', 'Later, or from files'], ['GitHub asks to wait. Try again in an hour.', 'Too many questions from your network', ''], ['... came damaged. Nothing was changed.', 'A download went wrong', 'Try again'], ['Download cut off. Nothing was changed.', 'The network stopped', 'Try again'],
    ['Another page drives the unit. Close it, then try again.', 'Only the page in control may install', ''], ['Web app ... is on the unit. Reload the page to use it.', 'Installed', 'Reload'], ['Update to ... was cut off. The old version was put back.', 'Power or network failed', 'Install again'], ['The unit does not answer. See its display.', 'It is still busy, or it stopped', 'Wait a minute, then restart it'],
    ['Not a firmware file.', 'Another kind of file', ''], ['File is for another board.', '', ''], ['File too new. Update the app.', '', '{Help > Check for updates}'], ['PA.VER missing. Pick every file of the web app.', 'Not all files were chosen', 'Choose all of them'],
  ],
};
const msgTable = t => tbl(['It says', 'Means', 'Do this'], MSG[t].map(([a, b, c]) => [`<i>"${inline(a)}"</i>`, inline(b), inline(c)]), 'msg');

/* ---------- SCPI ---------- */
// [header, ? asks and ! sets, values, what]
export const SCPI = {
  output: [
    ['OUTPut[:STATe]', '!?', 'ON, OFF', 'Output'], ['[SOURce]:VOLTage[:LEVel][:IMMediate][:AMPLitude]', '!?', '0 to 15 V', 'Set voltage'], ['[SOURce]:CURRent:LIMit[:AMPLitude]', '!?', 'up to 3 A', 'Current limit'], ['[SOURce]:CURRent[:LEVel][:IMMediate][:AMPLitude]', '!?', 'up to 3 A', 'The same'],
    ['[SOURce]:CURRent:LIMit:MODE', '!?', 'HOLD, FOLD, TRIP', 'What happens at the limit'], ['[SOURce]:CURRent:LIMit:DELay', '!?', '1 ms to 10 s', 'Time at the limit before TRIP'], ['[SOURce]:CURRent:LIMit:STATe', '?', '', 'What the limit does now'], ['OUTPut:MODE', '?', '', 'CV, CC or off'], ['OUTPut:MODE:EVENt', '?', '', 'How often the limit was reached'],
    ['OUTPut:RELay', '!?', 'AUTO, OPEN, CLOSed', 'Output relay. CLOS needs the output on'], ['OUTPut:RELay:CHARge', '!?', 'ON, OFF', 'Charge first'], ['OUTPut:DISCharge[:STATe]', '!?', 'ON, OFF', 'Discharge relay'], ['OUTPut:DISCharge:AUTO', '!?', 'ON, OFF', 'Discharge at every switch-off'], ['OUTPut:DISCharge:TIME', '!?', '1 to 10 s', 'Longest discharge'], ['SYSTem:RSENse[:STATe]', '!?', 'ON, OFF', 'Remote sense'],
  ],
  measure: [
    ['MEASure[:SCALar][:ALL]', '?', '', 'Voltage, current and power, each the mean of the aperture'], ['MEASure[:SCALar]:VOLTage[:DC]', '?', '', 'Voltage'], ['MEASure[:SCALar]:CURRent[:DC]', '?', '', 'Current'], ['MEASure[:SCALar]:POWer[:DC]', '?', '', 'Power'], ['READ[:ALL]', '?', '', 'As MEAS'], ['[SENSe]:APERture', '!?', '10 µs to 100 ms', 'Time of one measurement. Starts at 10 ms'],
    ['[SENSe]:CURRent[:DC]:RANGe[:UPPer]', '!?', 'A current', 'Keeps the range that fits it'], ['[SENSe]:CURRent[:DC]:RANGe:AUTO', '!?', 'ON, OFF', 'The unit picks the range'], ['[SENSe]:CURRent[:DC]:RANGe:LOW', '!?', '200 to 450 µA', 'Where Low ends'], ['[SENSe]:CURRent[:DC]:RANGe:MID', '!?', '20 to 50 mA', 'Where Mid ends'], ['[SENSe]:CURRent[:DC]:RANGe:STATe', '?', '', '0 fits, 1 over a fixed range, 2 left Low for High, 3 left Mid for High'], ['[SENSe]:CURRent[:DC]:RANGe:TIME', '?', '', 'Longest range change since the start'],
    ['[SENSe]:CURRent[:DC]:RANGe:MODE', '!?', 'SOFT', 'For older programs. One value'], ['[SENSe]:CURRent[:DC]:RANGe:PARTs', '!?', 'OLD, NEW', 'Range gate resistors fitted: OLD as in the V1.0 files, NEW 220 ohm and 4.7 kohm'], ['[SENSe]:CURRent[:DC]:HIDE', '!?', '0 to 1 s', 'No current is given for this time after a change of voltage'],
    ['ACQuire[:STATe]', '!?', 'ON, OFF', 'Sampling'], ['ACQuire:SRATe', '?', '', 'Current values a second'], ['ACQuire:PORT', '?', '', 'Port of the samples'],
  ],
  protect: [
    ['[SOURce]:VOLTage:PROTection[:LEVel]', '!?', '0.1 to 16 V', 'Over-voltage trip'], ['[SOURce]:CURRent:PROTection[:LEVel]', '!?', '1 mA to 3.3 A', 'Over-current trip'], ['[SOURce]:CURRent:PROTection:DELay', '!?', '0 to 1 s', 'Trip delay'], ['OUTPut:PROTection:SHORt', '!?', 'ON, OFF', 'Short guard'], ['[SOURce]:POWer:LIMit', '!?', '1 to 5 W', 'LDO power limit'], ['[SOURce]:VOLTage:MAXimum', '!?', '0 to 15.2 V', 'Voltage ceiling'], ['[SOURce]:CURRent:MAXimum', '!?', '1 mA to 3.3 A', 'Current ceiling'],
    ['SYSTem:FAULt[:LIST]', '?', '', 'Faults that are live'], ['SYSTem:FAULt:LOG', '?', '', 'The last 16 faults with time and value'], ['SYSTem:FAULt:CLEar', '!', '', 'Clears them'],
  ],
  cal: [
    ['[SENSe]:CURRent[:DC]:ZERO[:IMMediate]', '!?', '', 'Zeroes. Asked: 1 runs, 0 done, 2 and a reason when it stopped'], ['[SENSe]:CURRent[:DC]:ZERO:FULL', '!', '', 'Zeroes and waits until it repeats, 10 s or more'], ['[SENSe]:CURRent[:DC]:ZERO:CLEar', '!', '', 'Takes back a zero made with the output on'], ['[SENSe]:CURRent[:DC]:ZERO:STATe', '?', '', '1 when such a zero is active'], ['[SENSe]:CURRent[:DC]:ZERO:SWEep', '?', '', 'Percent of the zeroing in the background'], ['[SENSe]:CURRent[:DC]:ZERO:AUTO', '!?', 'ON, OFF', 'Zero at every start'],
    ['[SENSe]:CURRent[:DC]:CALibration[:IMMediate]', '!', '', 'Calibrate current. The output goes up to 15 V, with nothing connected, 4 minutes'], ['[SENSe]:CURRent[:DC]:CALibration:STATe', '?', '', 'How far it is'], ['[SENSe]:CURRent[:DC]:CALibration:ABORt', '!', '', 'Stops it'],
    ['CALibration:STATe', '?', '', 'Points taken, date and zero points'], ['CALibration:POINt', '!', 'item, meter value', 'Takes a point. Items: VSET, LDO, ADS0, ADS1, LOW, MID, HIGH, ISET'], ['CALibration:SAVE', '!', '', 'Writes the calibration'], ['CALibration:ABORt', '!', '', 'Ends without saving'],
  ],
  seq: [
    ['[SOURce]:BATTery', '?', '', 'State, charge and voltages of the battery'], ['[SOURce]:BATTery:STATe', '!?', 'OFF, ON, PAUSe', 'Runs it'], ['[SOURce]:BATTery:CURVe', '!?', '21 voltages', 'From empty to full, 5 % apart'], ['[SOURce]:BATTery:CAPacity', '!?', '0.1 mAh to 1000 Ah', 'Capacity, in Ah'], ['[SOURce]:BATTery:SOC', '!?', '0 to 100', 'Charge in percent'], ['[SOURce]:BATTery:RESistance', '!?', '0 to 200 Ω', 'Resistance'], ['[SOURce]:BATTery:CUToff', '!?', '0 to 15 V', 'Empty under this'], ['[SOURce]:BATTery:SPEed', '!?', '1, 10, 100', 'Drain speed'], ['[SOURce]:BATTery:EMPTy', '!?', 'OFF, HOLD', 'What happens when empty'],
    ['[SOURce]:SEQuence', '?', '', 'State, step and repeat'], ['[SOURce]:SEQuence:CLEar', '!', '', 'Removes all steps, repeats back to 1'], ['[SOURce]:SEQuence:ADD', '!?', 'shape, V, A, ramp s, hold s, stop A', 'Adds a step. Shapes: STEP, RAMP, HOLD, SIN, SQU'], ['[SOURce]:SEQuence:REPeat', '!?', '1 to 10000', 'Repeats'], ['[SOURce]:SEQuence:STATe', '!?', 'ON, OFF', 'Runs it'],
  ],
  trig: [
    ['TRIGger:PORT', '!?', 'OFF, IN, OUT', 'Direction of the trigger terminal'], ['TRIGger:EDGE', '!?', 'RISE, FALL', 'Edge for IN'], ['TRIGger:PULSe', '!?', 'delay s, width s', 'Delay and width of the pulse out'],
    ['TRIGger:ACTion', '!?', 'NONE, ON, OFF, SEQuence', 'What the unit does on a pulse in'], ['TRIGger:WHEN', '!?', 'BUS, ON, OFF, LIMit, STEP, FAULt', 'What sends a pulse out. BUS: only *TRG and the app'], ['TRIGger:EVENt', '?', '', 'Pulses in: run, count, then their times, newest first'],
  ],
  logic: [
    ['DIGital:ENABle', '!?', 'ON, OFF', 'Logic port'], ['DIGital:LEVel', '?', '', 'The eight levels as one number'], ['DIGital:STATe', '?', '', 'The same, or an error when the port is off'], ['DIGital:LISTen', '!?', 'OFF, UART, I2C, SPI', 'Reads the lines as a bus'],
    ['DIGital:DIRection', '!?', '0 to 255', 'Lines that are outputs, one bit each, D0 is bit 0'], ['DIGital:OUTPut', '!?', 'mask, value', 'Sets the outputs named in the mask'], ['DIGital:PULSe', '!', 'line, µs', 'Inverts one output for 1 µs to 1 s'],
  ],
  bus: [
    ['DIGital:MODE', '!?', 'OFF, SPI, I2C, UART', 'The bus the unit drives. One at a time, and it ends listening'],
    ['DIGital:UART:CONFigure', '!?', 'baud, 7 or 8, N or E or O, 1 or 2', 'Speed, bits, parity, stop bits. 3100 baud to 12.5 Mbaud'], ['DIGital:UART:WRITe', '!', 'hex', 'Sends the bytes'], ['DIGital:UART:READ', '?', '', 'What came in since the last read: bytes lost, bytes with errors, the bytes in hex, 256 at most'], ['DIGital:UART:TREAd', '?', '', 'The same with times, 192 bytes at most'],
    ['DIGital:SPI:CONFigure', '!?', 'Hz, 0 to 3, MSB or LSB, LOW or HIGH or NONE', 'Clock, mode, bit order, level of CS. 781.25 kHz to 50 MHz'], ['DIGital:SPI:TRANsfer', '?', 'hex', 'Sends the bytes and answers those that came back'],
    ['DIGital:I2C:CONFigure', '!?', '10 kHz to 1 MHz, in Hz', 'Clock'], ['DIGital:I2C:SCAN', '?', '', 'Addresses that answer, or NONE'], ['DIGital:I2C:WRITe', '!', 'address, hex', 'Writes the bytes'], ['DIGital:I2C:READ', '?', 'address, count', 'Reads bytes'], ['DIGital:I2C:WRRD', '?', 'address, count, hex', 'Writes, then reads without a stop between'], ['DIGital:I2C:FREE', '!?', '', 'Frees a bus that a part holds low. Asked: how often the unit did it by itself'],
    ['DIGital:TIME', '?', '', 'When the last 16 transfers were, as sample numbers'],
  ],
  system: [
    ['SYSTem:ERRor[:NEXT]', '?', '', 'The oldest error'], ['SYSTem:ERRor:COUNt', '?', '', 'How many wait'], ['SYSTem:ERRor:ALL', '?', '', 'All of them'], ['SYSTem:VERSion', '?', '', 'SCPI version'], ['SYSTem:CAPability', '?', '', 'What this firmware can do'], ['SYSTem:HARDware', '?', '', 'What is switched on, input voltage, charge pump'], ['SYSTem:POWer:SOURce', '?', '', 'USB-C or DC, and its voltage'],
    ['SYSTem:TIME', '!?', 'h,m,s', 'Clock, kept by the front panel'], ['SYSTem:DATE', '!?', 'y,m,d', 'Date. Set it before the time'], ['SYSTem:PANel', '?', '', 'Front panel'], ['SYSTem:PANel:BRIGhtness', '!?', '0 to 100', 'Display brightness'], ['SYSTem:PANel:STARt', '!?', 'HOME', 'First page. One value'],
    ['SYSTem:COMMunicate:LAN:ADDRess', '!?', '"address"', 'IP address'], ['SYSTem:COMMunicate:LAN:MASK', '!?', '"mask"', 'Mask'], ['SYSTem:COMMunicate:LAN:DHCP', '!?', 'ON, OFF', 'Address from the router'], ['SYSTem:COMMunicate:LAN:LINK', '?', '', 'Speed of the cable'], ['SYSTem:COMMunicate:USB:LINK', '?', '', 'Speed and address of the USB cable'], ['SYSTem:COMMunicate:DRIVer', '?', '', 'Who controls the unit'],
    ['SYSTem:SETTings:COUNt', '?', '', 'Goes up when a setting changes'], ['SYSTem:STReam', '?', '', 'Frames lost on the way'], ['SYSTem:RECord', '!?', 'ON, OFF', 'Shows REC on the display'], ['MMEMory:CATalog', '?', '', 'Files on the card'], ['MMEMory:DELete', '!', '"file"', 'Deletes a clip'],
    ['SYSTem:REMote', '!', '', 'Accepted, changes nothing'], ['SYSTem:LOCal', '!', '', 'Accepted, changes nothing'], ['SYSTem:RWLock', '!', '', 'Accepted, changes nothing'], ['SYSTem:PRESet', '!', '', 'As *RST'], ['SYSTem:REBoot', '!', '', 'Restarts. The output goes off'], ['SYSTem:FACTory', '!', '', 'All settings back, then restarts. Calibration stays'],
  ],
  common: [
    ['*IDN', '?', '', 'Maker, model, serial, firmware'], ['*RST', '!', '', 'Output off, settings of the output back'], ['*TST', '?', '', '0 when the start checks passed'], ['*CLS', '!', '', 'Clears errors and events'], ['*OPC', '!?', '', 'Done with what came before'], ['*WAI', '!', '', 'Waits for it'], ['*TRG', '!', '', 'A trigger'], ['*ESE', '!?', '0 to 255', 'Mask of events'], ['*ESR', '?', '', 'Events'], ['*SRE', '!?', '0 to 255', 'Mask of status'], ['*STB', '?', '', 'Status'],
    ['STATus:OPERation[:EVENt]', '?', '', 'What happened'], ['STATus:OPERation:CONDition', '?', '', 'What is now'], ['STATus:OPERation:ENABle', '!?', '', 'Mask'], ['STATus:QUEStionable[:EVENt]', '?', '', 'What went wrong'], ['STATus:QUEStionable:CONDition', '?', '', 'What is wrong now'], ['STATus:QUEStionable:ENABle', '!?', '', 'Mask'], ['STATus:PRESet', '!', '', 'Masks back'],
  ],
};
const ERR = [[-102, 'Syntax error', 'The line cannot be read'], [-104, 'Data type error', 'Text where a number belongs, or the other way'], [-108, 'Parameter not allowed', 'One value too many'], [-109, 'Missing parameter', 'A value is missing'], [-113, 'Undefined header', 'No such command'], [-131, 'Invalid suffix', 'The unit after the number does not fit'], [-200, 'Execution error', 'It could not be done'], [-203, 'Command protected', 'Another page controls the unit'], [-221, 'Settings conflict', 'Something else must be changed first. The reason follows'], [-222, 'Data out of range', 'Too high or too low'], [-224, 'Illegal parameter value', 'Not one of the words'], [-230, 'Data corrupt or stale', 'No new reading'], [-250, 'Mass storage error', 'The card failed'], [-252, 'Missing media', 'No card'], [-256, 'File name not found', 'No such file'], [-257, 'File name error', 'Not a possible name'], [-350, 'Queue overflow', 'Errors were not read'], [-363, 'Input buffer overrun', 'The line is over 575 characters'], [-365, 'No answer from 0x3C', 'The reason alone, for the logic port: no answer, bus held low, timed out, port off'], [-410, 'Query INTERRUPTED', 'A new line came before the answer was read'], [-430, 'Query DEADLOCKED', 'Too much at once']];
/** The part of a header that has to be typed. */
export const ERRORS = ERR;
export const short = h => h.replace(/\[[^\]]*\]/g, '').replace(/^:/, '').replace(/[a-z]/g, '');
const scpiTable = g => tbl(['Command', 'Values', 'Does'], SCPI[g].map(([h, m, v, d]) => { const s = short(h); return [`<code class="anchor" data-id="scpi-${s.replace(/[^A-Za-z]/g, '').toLowerCase()}" data-ix="${s}">${s}${m === '?' ? '?' : ''}</code>${m === '!?' ? ' <span class="dim">and ?</span>' : ''}`, inline(v), inline(d)]; }), g === 'system' || g === 'common' ? 'scpi tight' : 'scpi');
const errTable = () => tbl(['Number', 'Words', 'Means'], ERR.map(([n, w, d]) => [String(n), w, d]), 'tight');

/* ---------- words ---------- */
export const GLOSSARY = [
  ['Aperture', 'The time one SCPI measurement takes the mean of.', 'scpi#Measurement commands'], ['Averaging', 'Taking the mean of many samples. It lowers the noise.', 'concepts#Samples, readings and points'], ['Capture', 'A short recording made by a trigger.', 'capture#Captures'], ['CC', 'Constant current. The unit holds the limit and the voltage falls.', 'concepts#Constant voltage and constant current'], ['Charge', 'Current added up over time, in C or Ah.', 'concepts#Charge and energy'],
  ['Check', 'A figure compared with a limit, with pass or fail.', 'capture#Checks'], ['CV', 'Constant voltage. The unit holds the set voltage.', 'concepts#Constant voltage and constant current'], ['Cut-off', 'The voltage at which a battery counts as empty.', 'battrun'], ['Discharge', 'Pulling the output to 0 V after it is off.', 'do-output#Empty the device before the next start'], ['Energy', 'Power added up over time, in J or Wh.', 'concepts#Charge and energy'],
  ['Fault', 'Something the unit noticed about itself or the output.', 'faults'], ['Fold back', 'Lowering the current when the voltage falls at the limit.', 'do-output#Choose what happens at the current limit'], ['Hold-off', 'The wait after a trigger before the next one counts.', 'capture#Trigger'], ['Hysteresis', 'How far a signal must go back before it can trigger again.', 'capture#Trigger'], ['LDO', 'The output stage of the unit. It turns the voltage it does not need into heat.', 'settings#Protection'],
  ['Mark', 'A note at one time in the plot.', 'plot#Marks'], ['Means', 'A recording with one row for each block of samples.', 'files#Recordings of means'], ['Peak', 'The highest single sample.', 'plot#Peaks above the scale'], ['Range', 'One of three ways to measure current, each for its own size.', 'concepts#Three ranges'], ['Reading', 'The big figure, the mean of many samples.', 'concepts#Samples, readings and points'], ['Remote sense', 'Holding the voltage at the device instead of at the posts.', 'do-output#Correct for the drop in the leads'], ['RMS', 'The effective value, for heat.', 'analyze#Measure'],
  ['Sample', 'One value of the converter. A point of current is the mean of two, 2.5 µs.', 'concepts#Samples, readings and points'], ['Selection', 'A part of the plot with its own figures.', 'plot#Selections in the plot'], ['Settling', 'The first seconds after a change of voltage.', 'concepts#The capacitor of the unit'], ['Sleep current', 'What flows between the pulses.', 't-sleep'], ['Snap', 'Cursors jump to the nearest step of the current.', 'plot#Plot tools'], ['Trip', 'A protection that switched the output off.', 'faults'], ['VCC_EXT', 'The supply of the logic port, from your board.', 'logic'], ['Zero', 'What the unit reads when nothing flows, taken off.', 'concepts#Zero'],
].map(([term, text, ref]) => ({ term, text, ref }));
const glossary = () => `<dl class="gloss">${GLOSSARY.map(g => `<div><dt>${g.term}</dt><dd>${inline(g.text)} ${inline(`<<${g.ref}::More>>`)}</dd></div>`).join('')}</dl>`;

export const gen = {
  tasks: taskTable, keys: keysTable, glossary, 'faults-off': () => faultTable(1), 'faults-on': () => faultTable(0), 'scpi errors': errTable,
  ...Object.fromEntries(Object.keys(MSG).map(t => [`msg-${t}`, () => msgTable(t)])), ...Object.fromEntries(Object.keys(SCPI).map(t => [`scpi ${t}`, () => scpiTable(t)])),
  ...Object.fromEntries(['File', 'Edit', 'View', 'Instrument', 'Capture', 'Analysis', 'Tools', 'Help'].map(m => [`menu ${m}`, () => menuTable(m)])),
};
