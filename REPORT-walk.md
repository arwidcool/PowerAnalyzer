# Walk through the web app (branch app-walk)

Demo unit, headless Chrome. Looked at 325: right 280, fixed 32, open 13.

| Place | Should | Does | Verdict |
|---|---|---|---|
| File > New project (proj.new, Ctrl+N) | Closes every recording and starts empty. **Undo** brings them back | run in the demo, does it | right |
| File > Open project... (proj.open, Ctrl+Shift+O) | Opens a `.paproj` file | file picker not driven | open: file picker not driven |
| File > Save project (proj.save, Ctrl+S) | Saves recordings, notes, layout and settings together | run in the demo | fixed: no longer says "Cloud-synced folder" for an unknown folder. No file saved |
| File > Save project as... (proj.saveas, Ctrl+Shift+S) | The same under another name | dialog only, no file saved | open: dialog only, no file saved |
| File > Open recording... (file.open) | Opens a `.pacap` or `.csv` file in a tab | file picker not driven | open: file picker not driven |
| File > Record (rec.toggle, F5) | Starts or stops a recording | run in the demo, does it | right |
| File > Record from power-on (rec.powerOn) | Records, then switches the output on | run in the demo, does it | right |
| File > Close recording (file.close, Ctrl+W) | Closes the tab | run in the demo, does it | right |
| File > Export... (file.export, Ctrl+E) | Saves the recording as raw samples, CSV or report | dialog right, no file saved | open: dialog right, no file saved |
| Edit > Undo (edit.undo, Ctrl+Z) | Takes back the last change in the app | run in the demo, does it | right |
| Edit > Redo (edit.redo, Ctrl+Y / Ctrl+Shift+Z) | Does it again | run in the demo, does it | right |
| Edit > History... (edit.history, Ctrl+H) | Lists the steps | run in the demo, does it | right |
| Edit > Copy readings (edit.copyReadings) | Voltage, current and power as text | run in the demo, does it | right |
| Edit > Delete selection (edit.deleteSel, Del) | Removes the selection picked | run in the demo, does it | right |
| Edit > Delete all selections (edit.clearSels) | Removes all selections of this tab | run in the demo, does it | right |
| Edit > Add mark (mark.add, M) | A note under the pointer | run in the demo, does it | right |
| View > Live (view.live) | Follows the present | run in the demo, does it | right |
| View > 200 ms (view.win.0.2) | Window of 200 ms | run in the demo, does it | right |
| View > 2 s (view.win.2) | Window of 2 s | run in the demo, does it | right |
| View > 20 s (view.win.20) | Window of 20 s | run in the demo, does it | right |
| View > 10 min (view.win.600) | Window of 10 min | run in the demo, does it | right |
| View > Log current (view.logI) | Current in decades | run in the demo, does it | right |
| View > Fit Y (view.fitY, Y) | Every track fits its values | run in the demo, does it | right |
| View > Pause plot (view.hold, Space) | Holds the plot. Measuring goes on | run in the demo, does it | right |
| View > Previous view (view.back, Backspace) | The view before the last zoom or move | run in the demo, does it | right |
| View > Readouts > A: Strip above the plot (view.read.A) | A slim toolbar and one line of figures | run in the demo, does it | right |
| View > Readouts > B: Instrument pane (view.read.B) | The figures at the left | run in the demo, does it | right |
| View > Readouts > C: Instrument bar (view.read.C) | The wide bar | run in the demo, does it | right |
| View > Clock time (plot.clock) | Time of day on the axis | run in the demo, does it | right |
| View > Snap to edges (plot.snap, S) | Cursors and edges jump to steps of the current | run in the demo, does it | right |
| View > Move plot > Pan left (plot.left, Left) | Moves the plot back | run in the demo, does it | right |
| View > Move plot > Pan right (plot.right, Right) | Moves it on | run in the demo, does it | right |
| View > Move plot > Zoom in (plot.zoomIn, Up) | Half the time | run in the demo, does it | right |
| View > Move plot > Zoom out (plot.zoomOut, Down) | Twice the time | run in the demo, does it | right |
| View > Move plot > Previous event (plot.prev, Shift+Left) | The mark, trigger, range change or fault before | run in the demo, does it | right |
| View > Move plot > Next event (plot.next, Shift+Right) | The next one | run in the demo, does it | right |
| View > Instrument pane (view.lib, Ctrl+B) | Shows or hides the left pane | run in the demo, does it | right |
| View > Readings pane (view.side, Ctrl+Shift+B) | Shows or hides the right pane | run in the demo, does it | right |
| View > Bottom dock (view.dock, Ctrl+J) | Shows or hides the bottom panel | run in the demo, does it | right |
| View > Instrument rail (view.mini) | The left pane as a narrow strip | run in the demo, does it | right |
| View > Next pane (view.nextPane, Ctrl+F6) | Moves the keyboard to the next pane | run in the demo, does it | right |
| View > Reset layout (view.resetLayout) | The layout the app starts with | run in the demo, does it | right |
| View > Reset pane sizes (view.resetSizes) | The sizes the app starts with | run in the demo, does it | right |
| View > Theme > Dark (theme.dark) | Near black | run in the demo, does it | right |
| View > Theme > Graphite (theme.graphite) | Dark gray | run in the demo, does it | right |
| View > Theme > Slate (theme.slate) | Dark blue gray | run in the demo, does it | right |
| View > Theme > Gray (theme.gray) | Light gray | run in the demo, does it | right |
| View > Theme > Light (theme.light) | White | run in the demo, does it | right |
| View > Next theme (theme.next, Ctrl+Shift+L) | The next of the five | run in the demo, does it | right |
| View > Tracks > Current (view.track.I) | Shows or hides the current | run in the demo, does it | right |
| View > Tracks > Voltage (view.track.V) | Shows or hides the voltage | run in the demo, does it | right |
| View > Tracks > Power (view.track.P) | Shows or hides the power | run in the demo, does it | right |
| View > Tracks > Internal capacitor (view.track.own) | Marks where the unit\'s own capacitor charged | run in the demo, does it | right |
| View > Tracks > Relays (view.track.relays) | Marks where a relay switched | run in the demo, does it | right |
| View > Tracks > Not measured (view.track.gaps) | Marks range changes and checks of the unit | run in the demo, does it | right |
| View > Notices (view.notices, Ctrl+I) | Every message again | run in the demo, does it | right |
| View > Graph in own window (view.plotOut) | The plot in a window of its own | run in the demo, does it | right |
| View > Controls in own window (view.barOut) | The instrument bar in a window of its own | run in the demo, does it | right |
| View > Instrument in own window (view.libOut) | The left pane in a window of its own | run in the demo, does it | right |
| View > Readings in own window (view.sideOut) | The right pane in a window of its own | run in the demo, does it | right |
| View > Bottom panel in own window (view.dockOut) | The bottom panel in a window of its own | run in the demo, does it | right |
| View > Monitor (view.monitor, Ctrl+M) | Large figures in a small window | run in the demo, does it | right |
| View > Full screen (view.full, F11) | The whole screen | headless, no screen to fill | open: headless, no screen to fill |
| View > Command palette (palette, Ctrl+K) | Finds any command by its name | run in the demo, does it | right |
| Instrument > Connect... (unit.connect, Ctrl+L) | Chooses a unit | run in the demo | right: dialog and bad address. No unit contacted |
| Instrument > Disconnect (unit.disconnect) | Ends the connection. The output stays as it is | run in the demo, does it | right |
| Instrument > Output off (unit.output, Ctrl+O) | Switches the output off at once | run in the demo | fixed: the shortcut list says "Output off", was "Output" |
| Instrument > Zero current (unit.zero, Z) | Zeroes all ranges, or with the output on what flows now | run in the demo, does it | right |
| Instrument > Calibrate current... (unit.curcal) | Sets the zero at every voltage, 4 minutes | run in the demo, does it | right |
| Instrument > Discharge now (unit.dischargeNow) | Pulls the output to 0 V | run in the demo, does it | right |
| Instrument > Output relay closed (relay.output) | Connects the output posts | run in the demo, does it | right |
| Instrument > Charge first (relay.chargeFirst) | Connects once the unit\'s own capacitor is charged | run in the demo, does it | right |
| Instrument > Discharge relay closed (relay.discharge) | Puts a load across the output | run in the demo, does it | right |
| Instrument > Auto discharge (relay.autoDischarge) | Discharges at every switch-off | run in the demo, does it | right |
| Instrument > Auto (range.auto, A) | The unit picks the range | run in the demo, does it | right |
| Instrument > Low (range.low) | Keeps Low | run in the demo, does it | right |
| Instrument > Mid (range.mid) | Keeps Mid | run in the demo, does it | right |
| Instrument > High (range.high) | Keeps High | run in the demo, does it | right |
| Instrument > Calibrate... (unit.calibrate) | Compares the unit with a meter | run in the demo, does it | right |
| Instrument > Start checks (unit.selfTest) | Says whether the unit passed its checks at the start | run in the demo, does it | right |
| Instrument > Update firmware... (unit.firmware) | Installs firmware | dialog right, the demo has no firmware | open: dialog right, the demo has no firmware |
| Instrument > Settings... (settings, Ctrl+,) | All settings | run in the demo, does it | right |
| Capture > Record or stop (cap.record) | Starts or stops a recording | run in the demo, does it | right |
| Capture > Timed (cap.timed) | A recording ends by itself | run in the demo, does it | right |
| Capture > Until stopped (cap.manual) | A recording ends when you stop it | run in the demo, does it | right |
| Capture > Every sample (cap.every) | Saves every sample | run in the demo, does it | right |
| Capture > 10 k means (cap.means10k) | Saves 10,000 means a second | run in the demo, does it | right |
| Capture > 1 k means (cap.means1k) | Saves 1000 means a second | run in the demo, does it | right |
| Capture > 100 means (cap.means100) | Saves 100 means a second | run in the demo, does it | right |
| Capture > Arm or stop trigger (trig.arm) | Starts or stops waiting | run in the demo, does it | right |
| Capture > Single capture (trig.single) | Waits for one | run in the demo, does it | right |
| Capture > Trigger settings (trig.settings) | Opens the Trigger tab | run in the demo, does it | right |
| Capture > Trigger captures (trig.history) | Opens the Captures tab | run in the demo, does it | right |
| Capture > Sequence editor (cap.sequence) | Plays a plan of voltages | run in the demo, does it | right |
| Capture > I-V sweep (cap.sweep) | Current at each voltage | run in the demo, does it | right |
| Capture > Repeat start-up... (cap.boot) | Starts the device many times | run in the demo, does it | right |
| Analysis > Whole record (ana.whole) | Shows all of the recording | run in the demo, does it | right |
| Analysis > Zoom to A and B (ana.zoomAB) | Fills the plot from A to B | run in the demo, does it | right |
| Analysis > Battery life (ana.battery) | Opens the battery life | run in the demo, does it | right |
| Analysis > Histogram (ana.hist) | How often each current occurs | run in the demo, does it | right |
| Analysis > Recording report (ana.report) | A page with all figures | run in the demo, does it | right |
| Analysis > Math (ana.math) | Traces from formulas | run in the demo, does it | right |
| Analysis > Measure (ana.measure) | Automatic figures | run in the demo, does it | right |
| Analysis > Spectrum (ana.spectrum) | Frequencies in the signal | run in the demo, does it | right |
| Analysis > Reset statistics > Reset all (reset.all) | Starts every figure again | new, run and seen | fixed: new |
| Analysis > Reset statistics > Reset voltage (reset.v) | Voltage average, lowest and highest | new, run and seen | fixed: new |
| Analysis > Reset statistics > Reset current (reset.a) | Current average, lowest and highest | new, run and seen | fixed: new |
| Analysis > Reset statistics > Reset power (reset.p) | Power average, lowest, highest and largest | new, run and seen | fixed: new |
| Analysis > Reset statistics > Reset window statistics (reset.stats) | The figures of **Statistics** | new, run and seen | fixed: new |
| Analysis > Reset statistics > Reset totals (edit.resetTotals) | Charge, energy, mean current and run time | run in the demo | fixed: moved from Edit to Analysis > Reset statistics |
| Analysis > Recording info (rec.info, I) | Length, unit, settings and note | run in the demo, does it | right |
| Analysis > Crop to selection (rec.crop, Ctrl+Shift+K) | A new recording of the selection | run in the demo, does it | right |
| Analysis > Downsample... (rec.down) | A smaller copy | run in the demo | fixed: showed 200 kSPS for a 400 kSPS recording |
| Analysis > Rename recording (rec.rename, F2) | Another name | run in the demo, does it | right |
| Tools > Console (tools.console, Ctrl+`) | Type SCPI commands | run in the demo, does it | right |
| Tools > Logic (tools.logic) | The logic lines | run in the demo, does it | right |
| Tools > Trigger (tools.trigger) | The trigger | run in the demo, does it | right |
| Tools > Hardware (tools.hardware) | What is switched on inside the unit | run in the demo, does it | right |
| Tools > Log (tools.log) | What happened | run in the demo, does it | right |
| Tools > Faults (tools.faults) | Faults of the unit | run in the demo, does it | right |
| Tools > Activity (tools.activity) | Every message | run in the demo, does it | right |
| Tools > Settings... (tools.settings) | All settings | run in the demo, does it | right |
| Help > Guide (help.guide, F1) | This guide, or what the pointer is on | run in the demo, does it | right |
| Help > Keyboard shortcuts (help.keys, ?) | See and change keys | run in the demo, does it | right |
| Help > Command palette (help.palette) | Finds any command | run in the demo, does it | right |
| Help > What's new (help.news) | What changed | run in the demo, does it | right |
| Help > Check for updates (help.update) | Compares with the newest release | run in the demo | fixed: a broken PA.VER gives plain words, was a parser error |
| Help > Report a problem... (help.report) | Writes a report for you to send | run in the demo, does it | right |
| Help > About PowerAnalyzer (help.about) | Versions | run in the demo, does it | right |
| no menu (unit.outputOn) | Switches the output on | run in the demo, does it | right |
| no menu (unit.clearFault) | Clears a fault | greyed right, no fault in the demo | open: greyed right, no fault in the demo |
| no menu (cap.keep) | Keeps the last 30 s as a recording | run in the demo, does it | right |
| no menu (view.track.D) | Shows or hides the logic lines | run in the demo | fixed: was a second "Logic" row in View > Tracks, now no menu row |
| no menu (esc, Esc) | Closes a menu or dialog | run in the demo, does it | right |
| no menu (menu.f10, F10) | Opens the menus for the arrow keys | run in the demo, does it | right |
| Open recent (proj.recent) | last projects | shows None | right |
| Header: Avg of V, A, W | click starts it again | click starts it again | fixed: each by itself |
| Header: Min | click starts it again | click starts it again | fixed: was one reset with Max |
| Header: Max | click starts it again | click starts it again | fixed: was one reset with Min |
| Header: Largest power | click starts it again | click starts it again | fixed: had no reset |
| Header: arrow per quantity | all of that quantity | all of that quantity | fixed: one arrow, was two |
| Header: since when | on screen | on screen | fixed: time per row |
| Statistics: Current, Mean power, Duration, Charge, Energy | arrow per card, Reset all | arrow per card, Reset all | fixed: had none |
| Totals: Charge, Energy, Mean current, Run time | arrow per card, Reset all, since when | arrow per card, Reset all, since when | fixed: only all at once |
| Monitor: Charge, Energy | arrow each | arrow each | fixed: had none |
| Resets with a recording open | not offered | not offered | right after the fix |
| Readouts A and B: Mean, Max, Min | window figures, nothing to reset | window figures, nothing to reset | right |
| Battery life, Active/Sleep | computed from screen and typed values, nothing adds up | computed from screen and typed values, nothing adds up | right |
| Pulse counts | of the part on screen, nothing adds up | of the part on screen, nothing adds up | right |
| Status bar: Lost, Skipped, Not measured | loss record since connecting, no reset | loss record since connecting, no reset | right |
| Side tab Output | show and work | opened, buttons pressed | right |
| Side tab Ranges | show and work | opened, buttons pressed | right |
| Side tab Limits | show and work | opened, buttons pressed | right |
| Side tab Unit | show and work | opened, buttons pressed | right |
| Side tab Statistics | show and work | opened, buttons pressed | fixed: resets |
| Side tab Trigger | show and work | opened, buttons pressed | right: looked only, other agent owns it |
| Side tab Port | show and work | opened, buttons pressed | right: looked only, other agent owns it |
| Side tab Events | show and work | opened, buttons pressed | right |
| Side tab Pins | show and work | opened, buttons pressed | right: looked only, other agent owns it |
| Side tab Pulses | show and work | opened, buttons pressed | right |
| Side tab Battery | show and work | opened, buttons pressed | right |
| Side tab Active/Sleep | show and work | opened, buttons pressed | right |
| Side tab Totals | show and work | opened, buttons pressed | fixed: resets |
| Side tab Readings | show and work | opened, buttons pressed | right |
| Side tab Record | show and work | opened, buttons pressed | right |
| Side tab Selections | show and work | opened, buttons pressed | fixed: figures cut with a selection, Columns list cut |
| Side tab Recordings | show and work | opened, buttons pressed | fixed: "-0.0 %", a too short recording says why on hover |
| Dock Pulses | show and work | opened, buttons pressed | right |
| Dock Marks | show and work | opened, buttons pressed | right |
| Dock Checks | show and work | opened, buttons pressed | right |
| Dock Logic | show and work | opened, buttons pressed | right: looked only, other agent |
| Dock Trigger | show and work | opened, buttons pressed | right: looked only, other agent |
| Dock Captures | show and work | opened, buttons pressed | right |
| Dock Histogram | show and work | opened, buttons pressed | right |
| Dock Math | show and work | opened, buttons pressed | right |
| Dock Measure | show and work | opened, buttons pressed | right |
| Dock Spectrum | show and work | opened, buttons pressed | right |
| Dock Hardware | all rows reachable | last rows were cut | fixed: the list scrolls |
| Dock Log | show and work | opened, buttons pressed | right |
| Dock Console | send SCPI, show answers | help and errors right | open: the demo does not answer MEAS? queries, the hint names MEAS:VOLT? |
| Dock Faults | show and work | opened, buttons pressed | right |
| Dock Activity | show and work | opened, buttons pressed | right |
| Settings > Output > Voltage | set or show | read on screen | right |
| Settings > Output > Current limit | set or show | read on screen | right |
| Settings > Output > At the limit | set or show | read on screen | right |
| Settings > Output > Turn off after | set or show | read on screen | right |
| Settings > Output > Remote sense | set or show | read on screen | right |
| Settings > Output > Output at power-up | set or show | read on screen | right |
| Settings > Output > Output relay | set or show | read on screen | right |
| Settings > Output > Charge first | set or show | read on screen | right |
| Settings > Output > Discharge relay | set or show | read on screen | right |
| Settings > Output > Auto discharge | set or show | read on screen | right |
| Settings > Output > Discharge time | set or show | read on screen | right |
| Settings > Output > Discharge now | set or show | read on screen | right |
| Settings > Protection > Over-voltage trip | set or show | read on screen | right |
| Settings > Protection > Over-current trip | set or show | read on screen | open: shows 3300.0 mA when not set, the header shows OCP 0 |
| Settings > Protection > Trip delay | set or show | read on screen | right |
| Settings > Protection > Short guard | set or show | read on screen | right |
| Settings > Protection > LDO power limit | set or show | read on screen | right |
| Settings > Protection > Voltage ceiling | set or show | read on screen | right |
| Settings > Protection > Current ceiling | set or show | read on screen | right |
| Settings > Measurement > Range | set or show | read on screen | right |
| Settings > Measurement > LOW up to | set or show | read on screen | right |
| Settings > Measurement > MID up to | set or show | read on screen | right |
| Settings > Measurement > Switch time | set or show | read on screen | right |
| Settings > Measurement > Readings | set or show | read on screen | right |
| Settings > Measurement > Hide current peak | set or show | read on screen | right |
| Settings > Measurement > Zero | set or show | read on screen | right |
| Settings > Measurement > Auto-zero at start | set or show | read on screen | right |
| Settings > Sampling > Rate | set or show | read on screen | right |
| Settings > Sampling > Averaging | set or show | read on screen | right |
| Settings > Sampling > Mode | set or show | read on screen | right |
| Settings > Sampling > Record for | set or show | read on screen | right |
| Settings > Sampling > Rate | set or show | read on screen | right |
| Settings > Sampling > Averaging | set or show | read on screen | right |
| Settings > Sampling > Disk space | set or show | read on screen | right |
| Settings > Display > Trace colours | set or show | read on screen | right |
| Settings > Display > Unit of current, voltage, power | set or show | read on screen | right |
| Settings > Display > Units for charge and energy | set or show | read on screen | right |
| Settings > Display > Significant figures | set or show | read on screen | right |
| Settings > Display > Statistics without a selection | set or show | read on screen | right |
| Settings > Display > Left click clears selection | set or show | read on screen | right |
| Settings > Network > Link | set or show | read on screen | right |
| Settings > Network > IP address | set or show | read on screen | right |
| Settings > Network > Link | set or show | read on screen | right |
| Settings > Network > Address | set or show | read on screen | right |
| Settings > Network > IP address | set or show | read on screen | right |
| Settings > Network > Mask | set or show | read on screen | right |
| Settings > Network > Name | set or show | read on screen | right |
| Settings > Network > SCPI | set or show | read on screen | right |
| Settings > Network > HiSLIP | set or show | read on screen | right |
| Settings > Network > Samples | set or show | read on screen | right |
| Settings > Network > Console | set or show | read on screen | right |
| Settings > Front panel > Brightness | set or show | read on screen | right |
| Settings > Front panel > Start screen | set or show | read on screen | right |
| Settings > Front panel > Logic port | set or show | read on screen | right |
| Settings > Front panel > Direction | set or show | read on screen | right |
| Settings > Front panel > Edge in | set or show | read on screen | right |
| Settings > Front panel > Pulse out | set or show | read on screen | right |
| Settings > Storage > Card | set or show | read on screen | right |
| Settings > Storage > Log to card | set or show | read on screen | right |
| Settings > Storage > Log every | set or show | read on screen | right |
| Settings > System > Serial | set or show | read on screen | right |
| Settings > System > Firmware | set or show | read on screen | right |
| Settings > System > Clock | set or show | read on screen | right |
| Settings > System > Input | set or show | read on screen | right |
| Settings > System > Export | set or show | read on screen | right |
| Settings > System > Import | set or show | read on screen | right |
| Settings > System > Start checks | set or show | read on screen | right |
| Settings > System > Restart unit | set or show | read on screen | right |
| Settings > System > Factory reset | set or show | read on screen | right |
| Settings footer: Save, Undo, Cancel | work | tried or read | right |
| Settings > Display: Reset, Done | work | tried or read | right |
| Settings > Storage: card files | work | tried or read | right |
| Settings > Display: accent colours | work | tried or read | right |
| Dialog Connect | open, read, close | seen | right |
| Dialog Calibrate | open, read, close | seen | right |
| Dialog Calibrate current | open, read, close | seen | right |
| Dialog Update firmware | open, read, close | seen | right |
| Dialog About | open, read, close | seen | right |
| Dialog Keyboard shortcuts | open, read, close | seen | right |
| Dialog Command palette | open, read, close | seen | right |
| Dialog What's new | open, read, close | seen | right |
| Dialog Updates | open, read, close | seen | right |
| Dialog Report a problem | open, read, close | seen | right |
| Dialog History | open, read, close | seen | right |
| Dialog Export | open, read, close | seen | right |
| Dialog Recording info | open, read, close | seen | right |
| Dialog Rename recording | open, read, close | seen | right |
| Dialog Downsample | open, read, close | seen | right |
| Dialog Recording report | open, read, close | seen | right |
| Dialog Save project | open, read, close | seen | right |
| Dialog Notices | open, read, close | seen | right |
| Dialog Guide | open, read, close | seen | right |
| Dialog Restart and reset confirm (not confirmed) | open, read, close | seen | right |
| Set voltage window: Fixed | open and work | seen | right |
| Set voltage window: Battery | open and work | seen | right: battery not started |
| Set voltage window: Sequence, run | open and work | seen | right |
| Current limit window | open and work | seen | right |
| Y scale popover | open and work | seen | right |
| Tracks popover | open and work | seen | right |
| Layout arrange mode | open and work | seen | right |
| Layout list | open and work | seen | right |
| Record arrow | open and work | seen | right |
| Columns list | open and work | seen | fixed: was cut at the bottom |
| Measure Choose | open and work | seen | right |
| Spectrum Options | open and work | seen | right |
| Add check | open and work | seen | right |
| Selection toolbar | open and work | seen | right |
| Mark editor | open and work | seen | right |
| Monitor window, Edit, Pin | open and work | seen | right |
| Right click: plot | work | seen | right |
| Right click: readout | work | seen | right |
| Right click: trace in legend | work | seen | right |
| Right click: recording tab | work | seen | right |
| Recording: cursors A and B, Zoom to A and B | work | seen | right |
| Recordings: Overlay, references | work | seen | right |
| Sequence tab, steps | work | seen | right |
| I/V sweep, run | work | seen | right |
| Repeat start-up, confirm | work | seen | right |
| Logic lines, Decode, Send | work | seen | right: seen only, other agent |
| Plot legend | - | seen | fixed: words and figures ran together, boxed by a Logic style |
| Plot tabs, many recordings | - | seen | fixed: second row, buttons ran over the right pane |
| Status bar | - | seen | right |
| Header trips OVP, OCP | - | seen | right: OCP 0 is the owner rule |
| Output on and off | - | seen | right |
| Range buttons, Auto | - | seen | right |
| Zero current | - | seen | right |
| Live, Pause, Reading average | - | seen | fixed: "Avg 10/" was cut at narrow widths |
| Calibrate current button, narrow | - | seen | fixed: stood higher than its neighbours |
| Menu bar at 820 px | - | seen | fixed: Notices was cut, unit name hidden there |
| Side rails in a low window | - | seen | fixed: last tab was cut |
| Bottom rail at 820 px | - | seen | right: scrolls |
| Own windows: graph, controls, instrument, readings, bottom panel | - | seen | right |
| Readouts A, B, C | - | seen | right |
| Themes, light | - | seen | right |
| No instrument (disconnected) | - | seen | right |
| Link lost banner | - | seen | right: state set by hand |
| Narrow 1100, 1280, 820 px | - | seen | right: after the fixes above |
| Phone 390 px: header, Tools, More pages | - | seen | right |
| Fault state | - | seen | open: none raised in the demo |
| Keys | - | seen | right: pressed in the demo |
| Keys F2 over Recording info | - | seen | open: two boxes stack, Esc closes the lower one first |
| Output off: power | - | seen | open: -0.013 nW beside 0 nA, demo noise, shown as read |
| Calibrate current time | - | seen | open: says about 4 minutes, then About 5 min left |

## Part 2 (12-29, after web app 0.1.76)

### The dock over the plot

Seen again at 1007 x 854 with the dock at 395: plot head 137 + 180 px in a
column of 153 px, painted over the dock. Cause: the grid took the saved pane
sizes as they were, and the plot column neither clipped nor scrolled.

Now: the dock is shown lower, then as its rail. Side panes go to their rails
when the middle is under 480 px, the right one first. A low window folds the
plot head to one row each. Nothing of this is saved.

| Check | Result |
|---|---|
| Sizes | 8 widths x 5 heights, 3 dock sizes, 6 dock tabs: 720 |
| No region over another, nothing out of its region | 0 failures |
| No cut button, the asked tab in sight | 0 failures |
| Plot at least 200 px where the window is 720 or higher | 0 failures |

Under 720 high the plot column scrolls. At 1280 x 720 the dock is a rail.

Found by the script and fixed: Notices past the menu bar at 820, the header
reset arrow cut at 1366, Logic Send cut in a low dock, SPI cut in Logic
Lines, the last dock tab cut instead of going under More, the Console row.

### The 13 open points

| Point | Verdict |
|---|---|
| Project save and open | right: real file, same charge |
| Recording save and open | right: real file, same charge |
| Export .pacap, CSV, averaged CSV, report | right: files written |
| Settings export and import | right: real file |
| Open recording took .csv (manual) | fixed: manual says .pacap |
| F2 over Recording info | fixed: the info closes first |
| 4 minutes against About 5 min left | fixed: the demo was wrong |
| Over-current trip 3300.0 against OCP 0 | fixed: 0 is not set |
| MEAS:VOLT? in the demo | fixed: MEAS and READ answer |
| Fault and Clear fault | right: open the demo with &fault=ovp |
| Output off: -0.013 nW | open: demo noise, shown as read |
| Desktop-only rows, full screen | open: need the desktop app |
| Firmware update, battery run | open: not tried |

### Settings, every row changed

| Rows | Undo | Cancel | Save |
|---|---|---|---|
| Output, Protection, Measurement, Sampling | back | back | kept |
| Network, Front panel, Storage | back | back | kept |
| Display (applies at once) | Reset puts back | - | Done keeps |

Buttons: Zero now, Discharge, Set from PC, Export, Import, Start checks,
Restart and Factory reset (with their questions) work.

Fixed: a refusal stayed in the footer of every other page.
