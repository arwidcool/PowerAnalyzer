@@ menus | Menus | Menus | reference
> Every command of the app is in one of eight menus. A grey row says why when you point at it. The keys can be changed, see <<do-window#Make a key for a command>>.

![menu-file](A menu. Keys stand at the right, a check mark shows what is on.){w=52}

### File
%gen menu File

### Edit
%gen menu Edit

### View
%gen menu View

### Instrument
%gen menu Instrument

### Capture
%gen menu Capture

### Analysis
%gen menu Analysis

### Tools
%gen menu Tools

### Help
%gen menu Help

### The right end of the menu bar
| Item | Shows |
|---|---|
| **File name** | The open recording, project or unit |
| **Input warning** | The supply of the unit is too low or too high |
| **Zeroing Low range** | The unit zeroes itself in the background, in percent |
| **Layouts** | The layout in use. Click to change it, see <<layout#Layouts>> |
| **Layout** | Arrange sections and tabs |
| **Notices** | Every message again, with the number of new ones |
| **Update** | A newer version is there. Click to install it, see <<dialogs#Updates>> |

@@ bar | The instrument bar | Instrument bar | reference
> The controls you use all the time. **Detach** gives the bar a window of its own.

![ibar](The instrument bar, from output to record.)

### Output
| Item | Shows or does |
|---|---|
| **Output on** | Switches the output on with the set voltage and limit |
| **Output off** | Switches it off at once, [[Ctrl+O]] |
| **CV** | The unit holds the voltage |
| **CC** | The unit holds the current at the limit |
| **From the unit** | The state is read from the unit, not worked out by the app |

The button is grey when a fault is not cleared yet. Point at it to read why.

### Voltage
| Item | Shows or does |
|---|---|
| **Set voltage** | Opens the window to type the voltage, 0 to 15 V |
| **Voltage** | The voltage now. The slider under it sets a new one |
| **Avg** | The mean. A click starts it again |
| **Min** | The lowest sample. A click starts it again |
| **Max** | The highest sample. A click starts it again |
| **Reset voltage** | Starts all three again |

Right-click the readout for its unit and its settings.

### Current
| Item | Shows or does |
|---|---|
| **Current limit** | Opens the window to type the limit, up to 3 A |
| **Current** | The current now, in the unit that fits. The slider under it sets the limit |
| **Sleep** | The current between the pulses on screen. Shown when there are pulses |
| **Avg** | The mean. A click starts it again |
| **Min** | The lowest sample. A click starts it again |
| **Max** | The highest sample. A click starts it again |
| **Reset current** | Starts all three again |
| **Peak** | The highest sample on screen, on the bar |
| **OVP**, **OCP** | The set over-voltage and over-current trip, beside **Voltage** and **Current** |

### Power
| Item | Shows |
|---|---|
| **Power** | Voltage times current, sample by sample |
| **Avg** | The mean. A click starts it again |
| **Min** | The lowest value. A click starts it again |
| **Max** | The highest value. A click starts it again |
| **Largest** | The largest power. A click starts it again |
| **Reset power** | Starts all four again |

### Range
| Item | Shows or does |
|---|---|
| **Auto** | The unit picks the range, [[A]] |
| **Low** | Keeps the Low range, for up to 400 µA. The end can be set from 200 to 450 µA |
| **Mid** | Keeps the Mid range, for up to 20 mA. The end can be set from 20 to 50 mA |
| **High** | Keeps the High range, for up to 3 A |
| **Input** | The supply of the unit, USB-C or DC input |

The lit box is the range in use now. The number in it is its upper end.

### Live and readings
| Item | Does |
|---|---|
| **Live** | The plot follows the present |
| **Pause** | The plot stands still. The unit goes on measuring |
| **Readings a second** | How often the big figures change, each the mean of its time. The screen shows 30 a second at most |

### Zero and calibrate
| Item | Does |
|---|---|
| **Detach** | Gives the bar its own window |
| **Zero current** | Output off: zeroes all ranges. Output on: what flows now becomes 0 |
| **Zeroed** | A zero with the output on is active. Press it to undo |
| **Calibrate current** | Sets the zero for every voltage in all ranges, about 4 minutes. See <<dialogs#Calibrate current>> |

### Trigger, monitor, export and settings
| Item | Does |
|---|---|
| **Trigger** | Opens the trigger, and shows its state |
| **Monitor** | Large figures in a small window, [[Ctrl+M]] |
| **Export** | Saves the open recording as a file, [[Ctrl+E]] |
| **Settings** | Everything the unit and the app can be set to |

### Record
| Item | Does |
|---|---|
| **Timed** | Records for the time beside it. Click to change to **Until stopped** |
| **Until stopped** | Records until you press **Stop** |
| **Recording time** | `10 s`, `5 min`, `2 h`. Up to 36 h with every sample, 20 days with means |
| **Rate** | **400 kSPS** saves every sample. **10 k**, **1 k** and **100 means** save blocks |
| **Record** | Starts and stops, [[F5]] |
| **More ways to record** | **Record from power-on** |

While it records the bar shows the time and the size so far.

@@ plot | The plot | Plot | reference
> The live signal and every open recording, one tab each. Both work the same way.

![plot](The live plot: tabs on top, the legend, three tracks, the range bar and the overview.)

### Tabs over the plot
| Item | Does |
|---|---|
| **Live** | The signal now |
| **Recording tab** | Click opens it, the cross closes it, a right click opens its menu |
| **Open recording** | Opens a file |

### Tab menu
| Row | Does |
|---|---|
| **Rename** | Gives the recording another name |
| **Recording info** | Length, rate, unit and note |
| **Crop to selection** | A new recording of the selected part |
| **Downsample** | A smaller copy |
| **Use as reference** | Lays it under the other tabs. **Remove reference** ends that |
| **Export** | Saves it as a file |
| **Compare** | Lays the recordings over each other |
| **Close** | Closes this tab |
| **Close others** | Closes all other recordings |
| **Close all** | Closes all recordings |

### Plot tools
| Item | Does |
|---|---|
| **Shorter window** | Zooms in |
| **Longer window** | Zooms out |
| **Cursors A and B** | On: click sets A, [[Shift+Click]] sets B |
| **Y scale** | Fits every track, or fixes it |
| **Tracks** | Which tracks show, and how tall they are |
| **Snap** | Cursors and edges jump to the nearest step of the current |
| **Clock** | Time of day on the axis, instead of seconds |
| **Fit** | Live: follow the present. Recording: show all of it |
| **Plot in own window** | For a second screen |

### Legend and rate
| Item | Does |
|---|---|
| **Keep last 30 s** | Makes a recording of the last 30 s |
| **Current** | Shows or hides the track. Right-click for more |
| **Voltage** | Shows or hides the track |
| **Power** | Shows or hides the track |
| **Only current** | Hides the others |
| **Show all** | All three again |
| **Log axis** | As **Log I** |
| **Log I** | Current in decades |
| **Rate** | How many points a second the live plot draws. It does not change what is measured or recorded |
| **Averaging** | What a point is: every sample, the mean, or lowest and highest |
| **Window** | How much time the plot shows |
| **Type any length** | `350 ms`, `45 s`, `3 min`, `2 h` |

![rangestrip](The range strip under the plot: the unit goes from Low to High and Mid for one pulse, and back.){w=130}

![zoom-lines](Zoomed to 0.25 ms. Each sample is drawn, joined by a fine line.){w=130 pdf}

### The tracks
| Track | Shows |
|---|---|
| **Current** | What the device takes. The unit's own capacitor is taken off |
| **Voltage** | The output. Drag the line to set another voltage |
| **Power** | Voltage times current |
| **Range** | The range in use, along the time axis |
| **Logic** | The logic lines, when the port is on |
| **Internal capacitor** | Marks where the unit's own capacitor charged |
| **Relays** | Marks where a relay switched |
| **Not measured** | Marks range changes and checks of the unit. Off at first: the line goes on over them |

Drag the line between two tracks to share the height out.

### Move and zoom
| To | Do this |
|---|---|
| Zoom in time | [[Wheel]] at the place |
| Zoom to a box | [[Alt+Drag]] |
| Move along | [[Shift+Drag]], or [[Right-drag]] |
| Go back to the last view | [[Backspace]] |
| Follow the present | [[Double-click]], or [[Space]] |
| Jump between events | [[Shift+Left]] and [[Shift+Right]] |

The shortest window is 50 µs. That is 20 samples.

### The value axis
| To | Do this |
|---|---|
| Move the track up or down | [[Drag]] the axis |
| Zoom its height | [[Drag]] sideways, or [[Wheel]] over the axis |
| Type its ends | [[Double-click]] the axis |
| Fit it again | **Fit** on the axis, or [[Y]] for all tracks |

### Peaks above the scale
The line over the current and power tracks says what is done with tall peaks. Click it to choose.
| Choice | What it does |
|---|---|
| **In scale** | The scale takes in every peak on screen. This is how the app starts |
| **Labels** | The scale fits most pulses. A peak that is cut has its value on top |
| **Windows** | As **Labels**, with a small picture of the peak. Click it to go there |

**In scale** hides nothing. The other two show more of a small signal beside tall peaks.

### Values under the pointer
Point at the plot and a card shows time, current, voltage, power and range at that place. Over a pulse it adds the figures of that pulse. Over a gap it says why nothing was measured.

### Cursors
| Item | Shows |
|---|---|
| **A** | The first place |
| **B** | The second place |
| **Delta** | The time between, and the mean current, power and charge there |

They stay in place when you zoom. Turn the cursor button off to hide them.

### Selections in the plot
Drag over the plot to select a part. Drag an edge to change it. The card beside it has the figures and these buttons.

![selcard](The card of a selection.)

| Button | Does |
|---|---|
| **Save** | Keeps it with a name in **Selections** |
| **Zoom** | Fills the plot with it |
| **Use as Active** | Its mean and length go to the battery life |
| **Use as Sleep** | The same for the sleep part |
| **Find similar** | Finds every pulse like this one |
| **Copy for issue** | Figures as a table, for a bug report |
| **Delete** | Removes it |

### Marks
A mark is a note at one time. [[M]] sets one under the pointer. Double-click its flag to type. All of them are in the **Marks** tab at the bottom, see <<analyze#Marks>>.

### The plot menu
| Row | Does |
|---|---|
| **Live** | Follow the present |
| **Pause** | Hold the plot |
| **Whole recording** | Show all of it |
| **Zoom out** | Twice the time |
| **Fit Y** | Fit every track |
| **Log current** | Current in decades |
| **Add mark** | A note here |
| **Cursor A here** | Sets A |
| **Cursor B here** | Sets B |
| **Copy values here** | Time, current, voltage and power as text |
| **Save plot as PNG** | A picture, with the legend |
| **Save shown as CSV** | One row for each column on screen |
| **Zoom to selection** | Fills the plot with the selection |
| **Save selection** | Keeps it with a name |
| **Delete selection** | Removes it |
| **Delete all selections** | Removes all of this tab |

### The overview
The strip under the plot shows everything that is held. The orange frame is what the plot shows. Drag it to look back.
| Item | Shows or does |
|---|---|
| **Held** | How much of the past the live plot keeps |
| **Go back** | Type `30 s` to go there |
| **Go to** | In a recording: the time from its start |

### Bars over the plot
![faultbar](A red bar after an over-voltage trip, with Show the moment, Show faults and Clear fault.){w=150 pdf}

| Bar | What it says |
|---|---|
| **Fault** | What tripped, with **Show the moment**, **Show faults** and **Clear fault** |
| **Link** | Why there is no unit, with **Try again** or **Connect** |
| **Disturbed** | The readings are not right. Restart the unit |
| **Another program** | It controls the unit. This window reads only. **Take control** gives it back to you |
| **Agent** | A program is connected through the desktop app |

@@ left | The left pane | Left pane | reference
> The settings of the output on top, and what is happening below. Drag the line between the two halves.

### Output
![left-output](The tab Output.){w=64}

| Item | Does |
|---|---|
| **Output relay** | Connects the posts. **Open** holds it open. **Closed** needs the output on. **Auto** follows the output |
| **Discharge relay** | Pulls the output to 0 V while closed. Only with the output off |
| **Discharge** | Discharges for the set time |
| **Discharge now** | Discharges for the set time |
| **Auto discharge** | Discharges after every switch-off |
| **Charge first** | The posts connect once the unit's own capacitor is charged |
| **Remote sense** | The voltage is held at the sense wires, see <<do-output#Correct for the drop in the leads>> |

### Ranges
| Item | Shows or does |
|---|---|
| **Range** | Which range is in use, and where the current stands in it |
| **LOW up to** | Where the unit changes from Low to Mid, 200 to 450 µA |
| **MID up to** | Where it changes from Mid to High, 20 to 50 mA |

### Limits
| Item | Shows or does |
|---|---|
| **Highest, last 2 s** | Voltage and current against their limits |
| **Over-voltage trip** | Switches off above this voltage. 0: not set |
| **Over-current trip** | Switches off above this current. 0: not set |
| **Trip delay** | How long the current may be over it |
| **Short guard** | Switches off when the current stays over the limit |
| **LDO power limit** | The most heat in the output stage, 1 to 5 W. Not output power |

Each is explained in <<settings#Protection>>.

### Unit
| Item | Shows or does |
|---|---|
| **Connected** | The unit in use |
| **Link** | How it is connected |
| **Firmware** | Its version |
| **Device name** | The device you test. Each has its own limits |
| **Max voltage** | No higher voltage is taken. Empty: none |
| **Max current** | No higher limit is taken. Empty: none |
| **New device** | Another device with limits of its own |

### Statistics

| Item | Shows |
|---|---|
| **Current** | The mean, on a scale with lowest and highest |
| **Window** | Counts only what the plot shows |
| **Whole** | Counts everything since you connected |
| **Mean power** | Over the same time |
| **Duration** | The time counted |
| **Charge** | Current added up |
| **Energy** | Power added up |
| **Reset current** | Starts the current again. Every figure has its own arrow |
| **Reset all** | Starts all of them again |
| **Copy** | All of it as text |

![left-port](The tab In/Out: In, Off or Out.){w=52}

### Trigger
The short form of the **Trigger** tab at the bottom.
| Item | Does |
|---|---|
| **Arm** | Starts or stops waiting. Under it: what it waits for, and what fired last |
| **Source** | Current, voltage, power, a logic line or **Trigger in** |
| **Read D0** | Starts reading the logic line chosen |
| **Edge** | Rising, falling or both |
| **Level** | The value to cross |
| **Before trigger** | How much of the capture lies before it |
| **Logic lines** | High and low of each line now. Click one to trigger on it |

### In/Out
The trigger terminal of the unit. It takes a pulse from another instrument, or sends one. The unit times a pulse in to the sample.
| Item | Does |
|---|---|
| **In**, **Off**, **Out** | Direction of the terminal |
| **Pulses in**, **Last** | In: how many came, and when the last one did |
| **Edge** | In: **Rise** or **Fall** counts |
| **Recording** | In: **Start**, **Stop**, or both **In turn** |
| **Capture** | In: arms the trigger on the trigger terminal |
| **Mark** | In: a mark in the plot |
| **Set voltage** | In: this voltage, within the limit of the device |
| **Zero totals** | In: charge and energy count from 0 |
| **The unit** | In: switches the output on or off, or starts the sequence, at once |
| **Send on** | Out: what sends a pulse. The button, a trigger, a recording, output on or off, the limit, each sequence step or a fault |
| **Delay** | Out: from the event to the pulse |
| **Width** | Out: of the pulse, 3 µs to 100 ms |
| **Send pulse** | Out: sends one now |

A pulse in is 3.3 V or 5 V high. A pulse out is 3.3 V high, less into 50 Ω. What the app does on a pulse comes some ms late.

### Events
The last things that happened: range changes, triggers, faults. Click one to go there in the plot.

### Pins
| Item | Shows or does |
|---|---|
| **Logic port** | Turns it on |
| **D0 to D7** | Name and level of each line |
| **Name** | Your own name for the line |
| **Open Logic** | The tab with the lines over time |

### Instrument rail
**Fold to a rail** makes the pane a narrow strip with the main switches. Click a symbol to open what it stands for. The arrows at its foot open the pane again.

@@ right | The right pane | Right pane | reference
> What the measurement means. Everything follows the tab that is open: live or a recording.

### Record
Shown for a recording.
| Item | Shows or does |
|---|---|
| **Cursors** | Time, current and voltage at A and B, and between |
| **Whole record** | Charge, energy, mean, RMS, lowest and highest |
| **Length** | From the first to the last sample |
| **Samples** | How many |
| **Lost** | Samples that did not arrive |
| **Skipped** | Samples the unit left out while it set a voltage |
| **Range changes** | How often the range changed |
| **Faults during record** | Faults while it was recorded |
| **Export** | Opens the export |
| **Add to report** | Opens the report |

### Pulses
%show pulses
![right-pulses](Two kinds of pulse and the sleep between them.){w=74}

The app groups pulses that look alike. The percentage is the part of all charge moved, either way.
| Item | Shows or does |
|---|---|
| **Types** | One card for each kind |
| **Each** | One card for each single pulse |
| **Previous** | Shows the pulse before in the plot |
| **Next** | Shows the next one |
| **Pulse** | How often, peak, mean, length and charge. Double-click the name to change it |
| **Sleep between** | What flows between the pulses |
| **Pulses above** | A pulse starts over this current |
| **Auto** | The level follows the signal |
| **Overlay** | Lays all pulses of a kind over each other |
| **Copy** | The table as text |
| **Export CSV** | The table as a file |

### Battery
%show battery
![right-battery](Battery life from the pulses of the demo.){w=74}

| Item | Shows or does |
|---|---|
| **Battery life** | How long the cell lasts with the measured mean |
| **Charge by pulse** | Where the charge goes |
| **Capacity** | Of the cell, in mAh |
| **Self discharge** | What the cell loses by itself, in percent a month |
| **Margin** | Kept back for age and cold |
| **Voltage curve** | The chemistry. The voltage then falls as the cell empties |
| **Change** | The life with the values below |
| **Pulse 1 every** | Another interval for this pulse |
| **Sleep current** | Another sleep current |

### Active/Sleep
For a device with two states, when the pulses are not found or not there.
| Item | Shows or does |
|---|---|
| **Battery life** | From the two states |
| **Active** | Mean current and time of the active part |
| **Sleep** | Mean current and time of the sleep part |
| **From selection** | Takes both from the selection in the plot |
| **Mean current** | Typed by hand |
| **Time** | Typed by hand |

### Totals
| Item | Shows or does |
|---|---|
| **Charge** | Since the last reset |
| **Energy** | Since the last reset |
| **Mean current** | Over the run time |
| **Run time** | The time counted |
| **Reset charge** | Starts the charge again. Every total has its own arrow |
| **Reset all** | Starts all of them again |
| **Hold** | Holds the figures shown. Counting goes on |

### Readings
With the readouts above the plot, the full list of readings is here.

### Selections
| Item | Shows or does |
|---|---|
| **Whole** | Everything held, or the whole recording |
| **View** | What the plot shows |
| **Name** | A saved selection. Double-click to rename it |
| **+ Save selection** | Keeps the one in the plot |
| **Columns** | Which figures the table shows |
| **Copy** | The table as text |

### Recordings
%show recordings
![right-recs](The same stretch in two recordings.){w=74}

| Item | Shows or does |
|---|---|
| **Recording** | Each open recording and the live signal |
| **Change** | Charge against the recording on screen |
| **Overlay** | Lays it over the plot |
| **Align by drag** | Drag in the plot to move the overlay |
| **Align on trigger** | Puts both trigger points on each other |
| **Copy** | The table as text |

@@ analyze | Analyse tabs | Analyse | reference
> The group **Analyse** in the bottom panel. Each tab looks at the live signal or the open recording.

### Pulses
A table with one row for each kind of pulse, or with **Each** for each single one. Click a row to see it in the plot.
| Item | Shows or does |
|---|---|
| **Pulses above** | A pulse starts over this current |
| **Auto** | The level follows the signal |
| **Previous** | The pulse before |
| **Next** | The next pulse |
| **Overlay all** | Lays all pulses of the picked kind over each other |
| **Copy** | The table as text |
| **Export CSV** | The table as a file |
| **Types** | One row for each kind |
| **Each** | One row for each pulse |

### Histogram
![histogram](How often each current occurs. The left hill is sleep, the others belong to the pulses.)

| Item | Does |
|---|---|
| **Samples** | How often each current occurs |
| **Time above** | The share of time over each current |
| **Shown** | Counts what the plot shows |
| **A to B** | Counts between the cursors |
| **Colour by range** | The colour says which range measured it |

### Spectrum
![spectrum](The spectrum of the demo current, with the strongest lines at the side.)

| Item | Does |
|---|---|
| **Current** | Looks at the current |
| **Voltage** | Looks at the voltage |
| **50 Hz** | Slow changes, from the last seconds |
| **1 kHz** | Up to 1 kHz |
| **200 kHz** | Everything the samples hold |
| **Log** | Height in decades |
| **Options** | Window shape, averages, length |
| **Cursor here** | The strongest lines. Click one to see it |

### Measure
Automatic figures of what the plot shows, of each trace.
| Item | Shows |
|---|---|
| **Mean** | The mean |
| **RMS** | The effective value |
| **Min** | The lowest sample |
| **Max** | The highest sample |
| **Peak to peak** | Highest less lowest |
| **Frequency** | Of a repeating signal |
| **Duty** | The share of time it is over the value named there |
| **Rise time** | How long the step up between A and B takes |
| **Fall time** | How long the step down between A and B takes |
| **Settling to 1 %** | Until it stays within 1 % after the step between A and B |
| **Shown** | Measures what the plot shows |
| **A to B** | Between the cursors, or in the selection |
| **Choose** | Which figures show |
| **Copy** | The table as text |

A dash means that the figure does not exist for this signal, for example the frequency of a flat line.

### Math
%show math
![math](Two formulas: the resistance of the load and the charge of the view.){w=136}

Type a formula with or without a name: `R = V / I`. Up to 8 of them, each a track in the plot.
| You can use | Means |
|---|---|
| `I` `V` `P` `t` | Current, voltage, power, time |
| `+ - * / ^` | Add, subtract, multiply, divide, power |
| `abs(x)` `sqrt(x)` | Without its sign, square root |
| `log10(x)` | Decades. The value must have no unit: `log10(I / 1 A)` |
| `integral(x)` | Added up over the view |
| `deriv(x)` | Its slope |
| `lowpass(x, 100 Hz)` | Without what is faster, 0.04 Hz to 200 kHz |
| `mean(x, 10 ms)` `rms(x, 10 ms)` | Over a moving window, 2.5 µs to 10 s |
| `min(x, 10 ms)` `max(x, 10 ms)` | Over a moving window |

#### Fields and buttons
| Item | Does |
|---|---|
| **Formula** | Where you type it. [[Enter]] adds it |
| **Hide** | Hides the track |
| **Show** | Shows it |
| **Edit** | Changes the formula |
| **Delete** | Removes it |
| **Add** | Puts the cursor in the field |

Units are worked out. A formula that mixes them is refused with the reason, see <<messages#Formulas>>.

### Marks
Every mark with its time, and the figures from one to the next: mean, charge, energy. Click a row to select that stretch in the plot. **Export CSV** and **Copy** take the table along.

@@ capture | Capture tabs | Capture | reference
> The group **Capture** in the bottom panel: wait for something, collect it, judge it.

### Trigger
![trigdock-ref](The Trigger tab.){w=130}

{tight}
| Item | Values | Default | Does |
|---|---|---|---|
| **Source** | Current, Voltage, Power, Logic D0 to D7, Trigger in | Current | What is watched. **Trigger in** is a pulse at the trigger terminal |
| **Type** | Edge, Longer, Shorter, Missing | Edge | A crossing, a pulse longer or shorter than a time, or no crossing for a time |
| **Edge** | Rise, Fall, Both | Rise | The direction |
| **Pulse** | Over level, Under level | Over level | Longer, Shorter and Missing: which side of the level is the pulse |
| **Level** | Any value | 10 mA | The value to cross |
| **Hysteresis** | percent | 5 % | How far back past the level before the next one counts. Keeps noise out |
| **Hold-off** | up to 60 s | 50 ms | Wait after a capture |
| **Mode** | Auto, Normal, Single | Normal | **Auto** shows something also without a trigger, **Single** stops after one |
| **Length** | up to 20 s | 20 ms | Of a capture |
| **Before trigger** | 0 to 100 % | 20 % | Its share before the trigger point |
| **Arm** | | Off | Starts and stops waiting. Beside it: what it waits for, what fired last, and how many captures there are |

A logic line must be read. **Arm** starts that when no bus is read. **Read D0** does it at once.

The part **Trigger socket** is the same as <<left#In/Out>>.

### Captures
{tight}
| Item | Shows or does |
|---|---|
| **Capture** | One row for each catch: mean, peak, charge, lowest voltage, length. Click opens it in the plot |
| **Previous** | The one before |
| **Next** | The next one |
| **Newest** | The last one |
| **Captures kept** | 10 to 200. The oldest go first |
| **Copy** | The table as text |
| **Clear** | Removes all |
| **Current** | The overlay shows current |
| **Voltage** | The overlay shows voltage |

### Checks
%show checks
A check compares one figure with a limit, all the time and in every recording.
{tight}
| Kind | Fails when |
|---|---|
| **Peak current** | A sample is over the limit |
| **Mean current** | The mean of the window is over it |
| **Sleep current** | The current between the pulses is over it |
| **Charge per pulse** | A pulse takes more |
| **Total charge** | The charge is over it |
| **Lowest voltage** | The voltage falls under it. Not counted in the first 0.5 s after switching on |

#### Buttons and what a fail does
{tight}
| Item | Does |
|---|---|
| **Check** | Which figure is watched |
| **Limit** | The value it may not pass |
| **Add** | Adds it. **Cancel** leaves it |
| **Add check** | A new one |
| **Go to fail** | Shows the place in the plot |
| **Export report** | The results as a file |
| **Sound** | A tone when a check fails |
| **Save last 30 s** | Keeps a recording, 10 at most, 30 s apart |
| **Stop recording** | Ends the running one |
| **Output off** | Switches the device off |

**Unknown** means that samples are missing, so the check cannot say.

@@ logic | The Logic tab | Logic | reference
> Eight digital lines beside the current, sampled with it. Read a bus, see each line high or low, or drive a line yourself. The lines need 3.3 to 5.5 V from your board on VCC_EXT.

![logic](The Logic tab, Decode. The bytes stand under their signal, and as messages at the right.)

### Port and listen
%show logic
| Item | Does |
|---|---|
| **UART**, **I2C**, **SPI** | Which bus is read |
| **Read UART** | Starts reading. The port goes on with it. Again: stops |
| **Port** | Turns the port on or off. Off, every line is an input |
| **Lines** | Shows each line over time |
| **Decode** | Shows what was read as bytes |
| **Send** | Sends bytes from the unit |
| **In plot** | Shows the bytes under the tracks of the plot |

The unit samples one bus at a time, 400,000 times a second. The other lines are read a few times a second, drawn in blue.

**Nothing changes** means that the lines stand still. Check the supply on VCC_EXT, GND and the wires. The unit cannot measure that supply.

### Which pin is which
With the port off, the tab draws it as it stands on the front of the unit, with the pins of the chosen bus.

![logic-port](The logic port from the front, with the pins for UART.)

| Pin | Line | UART | I2C | SPI |
|---|---|---|---|---|
| 1 | **D6** | TX, to the RX of your device | | |
| 2 | **D7** | RX, to the TX of your device | | |
| 3 | **D0** | | | CS |
| 4 | **D1** | | | SCK |
| 5 | **D2** | | | MISO |
| 6 | **D3** | | | MOSI |
| 7 | **D4** | | SDA | |
| 8 | **D5** | | SCL | |
| 9 | **GND** | GND | GND | GND |
| 10 | **VCC_EXT** | 3.3 to 5.5 V | 3.3 to 5.5 V | 3.3 to 5.5 V |

### Lines
| Item | Does |
|---|---|
| **Name** | Your own name for the line |
| **High**, **Low** | The level now. The dot is green while it is high |
| **Output** | Makes the line an output, at the level it has |
| **High**, **Low** of an output | Sets the level |
| **Pulse** | Turns the level round for the pulse length at the left, 1 µs to 1 s |
| **Input** | Makes it an input again |

A line that is read or used by **Send** cannot be an output.

### Point, zoom and select
Works in **Lines** and **Decode**.
| Do | You get |
|---|---|
| Point at a line | Its level, how long it stays there, period and frequency. The plot above shows the same time |
| Point at the plot | The levels of the lines at that time |
| Click a line | The time it stays at that level is selected, with its charge and mean |
| Turn the wheel | Zoom |
| Drag | A selection |
| Drag with [[Shift]] | Moves the plot |
| Double-click | Back to live, or the whole recording |

**To output** makes a line an output with a level of its own. **Pulse** sets how long its pulse is. A line that a bus uses stays with the bus.

!caution Two outputs on one wire. | A line set as an output must not meet an output of your board. Every line is an input again after a restart, a fault and `*RST`.

### Decode
| Item | Does |
|---|---|
| **TX**, **RX**, **SDA**, **SCL**, **CS**, **SCK**, **MOSI**, **MISO** | Which line is which. The lines of one bus must be D0 to D3, D4 and D5, or D6 and D7 |
| **Speed** | The speed as read. UART finds it by itself with **Auto**, or type it |
| **Frame** | UART: 7 or 8 bits, parity, stop bits, and the level while nothing is sent |
| **Mode** | SPI: mode 0 to 3, which bit comes first, and the level of CS that selects the part |
| **Show as** | Text or hex in the boxes |
| **Messages** | One row for each UART line or transfer: time, text and hex |
| **Bytes** | One row for each byte |
| **Errors** | How many there are. Click: only those |
| **Copy** | Every byte as text |
| **Save as CSV** | Every byte as a file |

Click a row to go there in the plot, double-click to zoom in on it. With [[Shift]], another row selects the time between them. Click a box in the lines to see its row.

### Send
![logic-send](The Send view with UART, its log and the saved commands.)

| Item | Does |
|---|---|
| **Bus** | UART, I2C or SPI |
| **Speed** | UART 3100 baud to 12.5 Mbaud, I2C 10 kHz to 1 MHz, SPI 781.25 kHz to 50 MHz |
| **Frame** | UART: bits, parity, stop bits |
| **Mode** | SPI: 0 to 3, and which bit comes first |
| **CS active** | SPI: the level that selects the part. **None** leaves CS alone |
| **Actual speed** | The speed the unit makes of it |
| **Show pins** | Draws the port with the pins of the bus |
| **Use the pins** | Gives the lines to the bus. **Free the pins** takes them back |
| **Address** | I2C: the part, in hex |
| **Write**, **Read**, **Write then read** | I2C: the kind of transfer |
| **Scan** | I2C: finds the parts. Click one to use its address |
| **Free the bus** | I2C: clocks a part free that holds the bus low |
| **Text**, **Hex** | How you type the bytes |
| **Line end** | UART: what goes behind the text |
| **Send** | Sends once, up to 264 bytes |
| **Every**, **Repeat** | Sends again and again |
| **Log** | What was sent and what came back, to clear, copy or save |
| **Save** | Keeps the entry under a name. **Send** beside it sends it |
| **Repeat all** | Sends the saved commands in turn |

I2C and SPI read up to 100 kHz, UART up to 115200 baud.

@@ log | Log tabs | Log | reference
> The group **Log** in the bottom panel: what happened, and what the unit is.

### Log
Every event with its time, newest first. Click a line to go there.
| Item | Does |
|---|---|
| **Text** | Shows only lines with these words |
| **Logic** | Bytes from the logic lines |
| **Range** | Range changes. Off at the start, there are many |
| **Events** | Output, limits, recordings, triggers |
| **Faults** | Faults |

### Faults
![faults-tab](The Faults tab: faults of this session, and those the unit kept.){w=130 pdf}

Faults of the unit, also from before the last start. A row has the time, the code, the words and what was measured. **Copy** takes the list along, **Clear all** clears what is not live any more. All codes are in <<faults>>.

### Activity
Every message the app has shown, with its time.

### Hardware
![hardware-tab](The Hardware tab with what is switched on inside the unit.){w=112 pdf}

{tight}
| Item | Shows or does |
|---|---|
| **Numbered states** | What is switched on inside the unit now. Green is on |
| **Start checks** | {Instrument > Start checks} says whether the unit passed its checks at the start |
| **Read** | How often it is read |
| **Samples lost** | Since connecting |
| **Input** | USB-C or DC input |
| **Input voltage** | The supply of the unit |
| **Charge pump** | An inner supply. It moves with the set voltage |
| **Auto-range** | Whether the unit picks the range |
| **Front panel** | **Linked** when keys and lights answer |
| **Fan** | Its speed |
| **Logic port** | On or off |
| **Trigger port** | Off, in or out |
| **Current limited** | How often since connecting |
| **Range now** | The range in use |

### Console
![console-tab](The Console tab: SCPI lines, and the agent access.){w=112 pdf}

{tight}
| Item | Does |
|---|---|
| **SCPI** | Type a command, [[Enter]] sends it. [[Up]] brings the last one back |
| **Console** | The unit's own service lines. Desktop app only |
| **Copy as Python** | The lines you sent as a script |
| **Clear** | Empties the list |
| **Agent port** | Lets programs on this computer connect, see <<agents>> |

The commands are in <<scpi>>.

@@ status | Status bar and notices | Status bar | reference
> The bottom line says whether what you see is complete.

### Status bar
![statusbar-a](The left half of the status bar.){w=116}

![statusbar-b](The right half.){w=116}

{tight}
| Item | Shows |
|---|---|
| **Link** | How the unit is connected: USB, Ethernet, Demo or None. **view only**: this window changes nothing |
| **Stream** | Data from the unit |
| **Live** | Points a second in the live plot |
| **Record** | What a recording saves |
| **Buffer** | How full the live memory is. At 100 % the oldest goes |
| **Lost** | Samples that did not arrive. Should be 0 |
| **Skipped** | Samples the unit left out while it set the voltage |
| **Not measured** | Range changes, zero and supply checks. Nothing is lost. Shown with **View**, **Tracks**, **Not measured** |
| **Range** | The range now |
| **Zero** | Whether a zero is set for this voltage and range. With the output off, how far the reading is from 0 |
| **Voltage** | **Settling** for 5 s after a step |
| **Readings** | **Uncorrected**: the calibration is missing |
| **Faults** | How many. Click for the list |
| **Render** | Pictures a second on this screen |
| **F1** | Opens this guide |

### Notices
Every message is kept here with its time, 200 at most, also the ones you missed. Press one that belongs to a moment to go there. **Clear all** empties the list. Open it with [[Ctrl+I]].

### Messages at the bottom
Short messages come up for a few seconds. Point at one to keep it. Click to close it. The words are in <<messages>>.

@@ layout | Panes, layouts and windows | Layout | reference
> Put every part where you want it. The app keeps it.

### Pane buttons
| Button | Does |
|---|---|
| **To the edge** | Leaves only the names at the edge. A click slides the pane out |
| **Dock** | Puts a pane that slid out back in place |
| **In own window** | Gives it a window. Closing that puts it back |
| **Fold to a rail** | The left pane as a narrow strip |
| **Two panels** | Splits the bottom panel in two |
| **Resize** | Drag the edge. Double-click puts it back |
| **More** | Tabs that do not fit, and hidden ones |

In a small window the bottom panel gets lower, then the side panes show as their rails. The sizes you set come back in a larger window.

### Move a tab
Right-click its name.
| Item | Does |
|---|---|
| **Move left**, **Move right** | One place on |
| **Split right** | Gives it a panel beside the others |
| **To other panel** | With two panels: over to the other one |
| **Hide** | Takes it away. **More** brings it back |

### Layouts
| Layout | For |
|---|---|
| **Default** | Your own |
| **Start** | A large plot, all panes at the edges |
| **Bench** | Settings and readings, log, math and measure |
| **Sleep current** | Statistics, histogram and pulses |
| **Battery** | Battery life and totals |
| **Logic** | The logic lines |
| **Save as** | Keeps what you have now under a name |
| **Rename** | Another name, 24 letters at most |
| **Delete** | Removes your own one |

![layout-sleep](The Sleep current layout: statistics, histogram and pulses around the plot.){w=150 pdf}

### Arrange
![arrange](Arranging: every section has a handle.){w=150}

| Item | Does |
|---|---|
| **Handle** | Drag it, or click for **Move up**, **Move down**, **To left**, **To right**, **To bottom** and **Hide** |
| **Hidden** | What you took out. Drag it back or click it |
| **Undo** | One step back |
| **Reset** | The app's own layout |
| **Done** | Ends it |

### Readouts
{View > Readouts} has three places for the big figures.
| Choice | Looks like |
|---|---|
| **A: Strip above the plot** | A slim toolbar and one line of figures |
| **B: Instrument pane** | Figures at the left, with statistics |
| **C: Instrument bar** | The wide bar, as in this manual |

### Windows
The plot, the bar, each pane, the bottom panel, the monitor and this guide can have their own window. They show the same live data, and the keys work in all of them. They open where they were last.

@@ phone | On a phone | Phone | reference
> Open the unit's address on a phone and the app shows one column. Everything of the large window is there.

![phone](The app on a phone.){w=62}

### The screen
| Area | Has |
|---|---|
| **Top** | Output, its state and the link |
| **Readings** | Voltage, current and power. Press the set value to change it |
| **Plot** | **Tools** shows the plot's buttons |
| **Pulses** | The pulse table |
| **Log** | The log |
| **Battery** | Battery life |
| **More** | Everything else, each on a page of its own |

### Fingers
| To | Do this |
|---|---|
| Move along | One [[finger]] |
| Zoom | [[Pinch]] with two |
| Read a value | [[Tap]] |
| Open the plot menu | [[Long press]] |

### The bar at the bottom
| Button | Does |
|---|---|
| **Record** | Starts and stops |
| **Pause** | Holds the plot |
| **Zero current** | As in the large window |
| **Range** | Opens the choice of ranges |

### Help on a phone
**?** at the top of a page opens the guide at that page. **Guide** in **More** opens it from the start.
