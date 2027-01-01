@@ sequence | Sequence editor | Sequence | reference
> Plays a plan of voltages on the output, timed by the unit. Open it with {Capture > Sequence editor}.

![sequence](The sequence editor: the plan drawn, its steps, and the settings of the step picked.)

### Steps table
| Item | Does |
|---|---|
| **Add step** | A new one after the step picked |
| **Delete step** | Removes the step picked |
| **Sine** | Adds a sine |
| **Square** | Adds a square wave |
| **From capture** | Makes steps from the voltage of an open recording |
| **From CSV** | Makes steps from a file of time and voltage |
| **Repeat** | Plays the whole plan again, up to 10,000 times |
| **Import CSV** | Loads steps that were saved before |
| **Save** | Keeps the steps as a CSV file |
| **Steps** | This editor |
| **I/V sweep** | The sweep, see <<sweep>> |

The mean of a long recording becomes at most 256 steps. A dialog shows how close they come before you take them.

### Step
| Item | Values | Does |
|---|---|---|
| **Shape** | Step, Ramp, Hold, Sine, Square | **Step** jumps, **Ramp** moves evenly, **Hold** stays |
| **Voltage** | 0 to 15 V | At the end of the step |
| **Current limit** | up to 3 A | For this step |
| **Ramp** | 0 s and up | Time to get there |
| **Hold** | 0 s and up | Time to stay |
| **Period** | from 1 ms | Of a sine or square |
| **Record this step** | On, Off | Saves it as a recording. Steps under 1 s apart share one |
| **Then** | Next | What follows. The unit plays the steps in order |
| **Stop if current over** | Any current | Ends the sequence with the output off |

### Run
| Item | Shows or does |
|---|---|
| **Steps** | How many, 256 at most |
| **Repeats** | How often |
| **Run time** | Of all of it |
| **Smallest step time** | 250 µs |
| **Recordings** | How many it makes |
| **At the end** | **Output off**, or **Stay on** with the last voltage |
| **Run sequence** | Starts. The button then stops it |
| **Check** | Looks for steps that cannot be played, and lists them under the button |
| **Limits** | 238 µV and 839 µA are the smallest changes |


@@ sweep | I/V sweep | I/V sweep | reference
> Steps the voltage and measures the current at each. Open it with {Capture > I/V sweep}.

![sweep](A sweep in the demo. Its load pulses, so the curve jumps. A resistor or an LED gives a smooth one.){w=70}

### Settings of a sweep
| Item | Default | Does |
|---|---|---|
| **Start** | 0 V | First voltage |
| **Stop** | 3.3 V | Last voltage |
| **Step** | 100 mV | From one point to the next, 5 mV at least |
| **Time per step** | 200 ms | 50 ms to 60 s. The second half of it is measured |
| **Current limit** | 100 mA | Protects the device |
| **And back** | Off | Goes down again, to see hysteresis |
| **Points** | | How many, 256 at most |
| **Start sweep** | | Turns the output on and starts. At the end the output goes off |

### The curve
A point at the limit is marked, with the voltage measured there.

| Item | Does |
|---|---|
| **Log I** | Current in decades |
| **Save CSV** | Voltage and current of each point |

@@ bootruns | Repeat start-up | Repeat start-up | reference
> Starts the device many times and lays the starts over each other. Open it with {Capture > Repeat start-up...}.

![boot](Ten starts of the demo device.)

### Settings of the runs
| Item | Values | Does |
|---|---|---|
| **Runs** | 2 to 100 | How often it starts |
| **On time** | 10 ms to 60 s | How long each start is measured |
| **Off time** | 0.1 to 600 s | The pause between |
| **Discharge between runs** | On, Off | Pulls the output to 0 V in the pause |
| **Voltage** | | The set voltage. Change it in the instrument bar |
| **Start** | | Asks, then starts the runs. The button then stops them |

### The results
| Item | Shows |
|---|---|
| **Peak current** | Highest sample of a run |
| **Charge** | Of the on time |
| **Settled after** | When the current stays near its end value |
| **Energy** | Of the on time |
| **Mean** | Over all runs |
| **Lowest** | The smallest of them |
| **Highest** | The largest of them |
| **Spread** | The standard deviation |
| **Run** | One row for each. A run that differs from the others is marked |
| **Log I** | Current in decades |
| **Export CSV** | The table as a file |

Click a run to open its samples as a recording.

@@ battrun | Simulated battery | Battery mode | reference
> The output behaves like a battery that empties: the voltage follows the charge drawn, and dips when the current rises. No real battery is connected. Press **Set** over the voltage and choose **Battery**.

![battery-pick](Choosing a battery in the voltage window.){w=90}

### Choosing a battery
| Item | Does |
|---|---|
| **Fixed** | Back to a plain voltage |
| **Battery** | This window |
| **Sequence** | A saved plan, see <<sequence>> |
| **Chemistry** | NMC, NCA, LiPo, LFP, LTO, NiMH, Alkaline, CR2032, Lead-acid, or your own |
| **Cells in series** | The pack may have 15 V at most |
| **Start charge** | Where to start, in percent |
| **Capacity** | How much it holds |
| **Resistance** | Sets how far the voltage dips under load |
| **Cut-off** | The voltage at which it counts as empty |
| **Drain speed** | **Real**, 10x or 100x. Faster makes a test of days short |
| **When empty** | **Output off**, or **Hold** the last voltage |
| **Import curve** | A file with charge and voltage |
| **Save battery** | Keeps your own |
| **Start battery** | Starts |

#### Values the app starts with
| Chemistry | Capacity | Resistance | Cut-off per cell |
|---|---|---|---|
| **NMC** | 2.5 Ah | 30 mΩ | 3.0 V |
| **NCA** | 3.35 Ah | 50 mΩ | 2.8 V |
| **LiPo** | 0.74 Ah | 100 mΩ | 3.0 V |
| **LFP** | 1.5 Ah | 30 mΩ | 2.8 V |
| **LTO** | 1.3 Ah | 5 mΩ | 1.8 V |
| **NiMH** | 2.0 Ah | 25 mΩ | 1.0 V |
| **Alkaline** | 2.5 Ah | 150 mΩ | 0.9 V |
| **CR2032** | 0.225 Ah | 15 Ω | 2.1 V |
| **Lead-acid** | 7 Ah | 30 mΩ | 1.9 V |

Take those of your own cell when you have them.

The unit's screen has the same batteries, from its card: **SETUP**, **Battery**.

### While it runs
| Item | Shows or does |
|---|---|
| **Battery** | Charge left, in percent and mAh |
| **Pause** | Holds the charge |
| **Resume** | Goes on |
| **Set charge** | Jumps to another charge |
| **Stop battery** | Switches the output off and ends the battery |
| **Other battery** | Choose another one |

The current that charges the unit's own capacitor is not counted.

@@ monitor | Monitor | Monitor | reference
> Large figures in a small window that you can put anywhere. Open it with [[Ctrl+M]].

![monitor](The monitor as it starts.){w=70}

### Monitor window
| Item | Does |
|---|---|
| **Edit** | Choose what it shows |
| **Pin** | Keeps it on top |
| **Monitor in own window** | For another screen |
| **Close** | Closes it |

### What it can show
**Current**, **Voltage**, **Power**, **Mean window**, **Max window**, **Charge**, **Energy**, **Range**, **Output state** and **Faults**, with charge and energy in C and J or in Ah and Wh. The window is the one of the plot.

@@ recordings | Recordings | Recordings | reference
> What you can do with a recording once it is open.

### Recording info
![recinfo](Recording info.){w=100}

Open it with [[I]].
| Item | Shows or does |
|---|---|
| **Started** | Date and time |
| **Length** | From the first to the last sample |
| **Sample rate** | Of the file |
| **Samples** | How many |
| **Lost** | Samples that did not arrive |
| **Skipped** | Samples the unit left out while it set a voltage |
| **Not measured** | Range changes and checks |
| **Parts** | How many files, and their size |
| **Unit** | Which unit made it |
| **Firmware** | Its version |
| **Calibration** | Date, and how many zero points |
| **Output** | Voltage, CV or CC, and limit at the start |
| **Range** | Auto or fixed, with the range ends |
| **Readings** | Whether the calibration is applied |
| **Note** | Your own words. They are saved with copies of it |
| **Rename** | Another name |
| **Copy** | All of it as text |

### Crop to selection
Makes a new recording of the selected part, with every sample. The old one stays. [[Ctrl+Shift+K]].

### Downsample
| Item | Does |
|---|---|
| **Now** | Rate and size now |
| **New rate** | 100 k, 10 k, 1 k, 100 or 10 a second |
| **New size** | What it will take |
| **Downsample** | Makes a smaller copy with mean, lowest and highest of each block |

Charge and energy stay right. Single samples are gone in the copy.

### Rename a recording
Type a name and press **Rename**. Exports and projects use it. A file on disk keeps its own name. [[F2]].

### Compare recordings
![compare](Two recordings over each other.){w=108}

Up to five others can lie over the one on screen. Each has a chip in the legend.
| Item | Does |
|---|---|
| **Show** | Shows it |
| **Hide** | Hides it |
| **Align by drag** | Drag in the plot to move it |
| **Align at trigger** | Puts the trigger points on each other |
| **Align at start** | Back to where it began |
| **Remove** | Takes it off the plot |
| **From file** | Opens another one for this |
| **Add recording** | Another one from the open tabs, or a file |
| **References** | The table at the right: mean, change, peak, charge, energy and length of each |

### Recording report
A page with the plot, totals, checks and the set-up of the unit. **Save as HTML** makes a file that opens without the app. **Copy** takes the figures as text.

### History
[[Ctrl+Z]] takes back selections, marks, names, crops and the like. {Edit > History...} lists the steps. Click one to go back to it. What the unit did is not taken back.

@@ dialogs | Dialogs | Dialogs | reference
> Every dialog, one by one. [[Esc]] closes any of them.

### Connect
![connect](Connect. The demo is always in the list.){w=110}

| Item | Does |
|---|---|
| **Instrument** | Units used before and, in the desktop app, found on the network |
| **PowerAnalyzer Demo 0** | A made-up signal, no unit |
| **Address** | Type an address, over USB always `10.77.0.1` |
| **Add** | Puts it in the list |
| **Connect to the last unit at start** | Does it by itself next time |
| **VISA resource** | The same address for a VISA program. **Copy** takes it |
| **View only** | Shows the readings and never changes a setting |
| **Connect** | Connects to the unit picked |

### Set voltage and current limit
![setwin](The window behind Set. The small buttons keep values you use often.){w=90}

| Item | Does |
|---|---|
| **Value** | Type it, `3.3` or `250 mA` |
| **Up** | One step more |
| **Down** | One step less |
| **Step** | How large a step is |
| **Scale** | Drag to choose |
| **Save this value** | Keeps it as a button, 8 at most. Press such a button to use it |
| **Rename** | Another name for a button |
| **Remove** | Takes a button away |
| **At the limit** | For the limit: hold, fold back or turn off |
| **Turn off after** | For **Turn off**: 1 ms to 10 s |
| **Set** | Sends it to the unit. Nothing changes before |

### Output stays off
Shown when the unit, or the sequence in it, is set above the limits of the device. With the output on, or a trigger pulse that can switch it on, the card is called **Above the device limits**.
| Item | Does |
|---|---|
| **Use safe values** | Lowers voltage and limit to what the device takes |
| **Change device** | Goes to the limits of the device |
| **Output off** | Switches it off when it is on |
| **Trigger off** | A pulse at the trigger terminal no longer switches the output on |

### Export
![export-ref](Export.){w=130}

| Item | Does |
|---|---|
| **Raw samples, .pacap** | The recording as it is, for this app and Python |
| **CSV, every sample** | One line for each 2.5 µs |
| **CSV, averaged** | One line for each block, with mean, lowest and highest |
| **Block length** | From 1 ms down to a sample |
| **Report, HTML** | A page with everything |
| **Whole record** | From start to end |
| **Shown** | What the plot shows |
| **A to B** | Between the cursors |
| **Current** | A column |
| **Voltage** | A column |
| **Power** | A column |
| **Range** | A column |
| **Logic** | A column |
| **Settings at the top** | Lines about the unit and how it was set |
| **Corrected current** | CSV: on takes off the peaks of range changes, off gives the current as measured |

### Calibrate current
![curcal](Calibrate current.){w=120}

Sets what the unit reads with nothing connected, at each voltage and in all three ranges. It takes about 4 minutes and needs no meter.
1. Let the unit run for 20 minutes, so it is warm. The dialog shows how long it has been on.
2. Take everything off the output posts.
3. Press **Start**. The output goes through its voltages by itself.
  => The dialog says when it is done and what changed.
  !! It stops | Something is connected, or a fault came up. The old values stay.

Do it when readings near 0 differ from voltage to voltage. For a single measurement, **Zero current** is enough.

### Calibrate
![calibrate](Calibrate. What to do now is orange, with its number.){w=150}

Compares the unit with your multimeter and corrects it, step by step. How to do it: <<do-measure#Calibrate with a multimeter>>.

| Item | Does |
|---|---|
| **Type the values** | You read the meter and type about 35 values |
| **Connected meter** | The app reads the meter. More points, nothing to type |
| **Resistors** | Three, one for each range |
| **Electronic load** | For mid and high current. Low current and the limit take a resistor |
| **Nothing** | Voltage and zero only. The current stays as it is |
| **Put back a file...** | Loads an old calibration into the unit and saves it |
| **Save and start** | Saves the old calibration as a file, then begins |
| **Wires are ready** | Tests the wires with a small voltage, then goes on |
| **Skip step** | Leaves the step out |
| **Skip** | Leaves the point out |
| **It is right** | The connected meter is far from the unit at the first voltages. Use its value all the same |
| **Back** | One point back |
| **Stop** | Output off, old calibration back |
| **Save report...** | An HTML file with the unit, the meter, every point and the errors before and after |
| **Save** | Keeps the new calibration in the unit |

| Step | Corrects |
|---|---|
| **Voltage** | The voltage the unit makes and the voltage it reads |
| **Zero current** | What it reads with nothing connected |
| **Low current**, **Mid current**, **High current** | The three ranges |
| **Current limit** | Where the unit stops the current |

After each step the unit goes to voltages and currents in between and compares again. The table at the end shows the largest error there, before and after.

**Connected meter**

| Item | Does |
|---|---|
| **Connection** | **USB or serial**, **Network** or **VISA** |
| **Meter** | What it speaks: SCPI, Keithley, Rigol, OWON, Fluke, a meter that sends by itself, or **Other** |
| **Commands** | The lines sent to the meter. Change them for any other meter |
| **Test** | Reads the meter. Shows its answer and what the app understood |

A reading counts when five in a row lie close together. The window shows how many it took, their spread and the wait.

!note The unit's own page cannot reach a meter. | Browsers allow it on your PC's own address only. The window gives you a small helper for that. It needs Python.

!caution The unit gets no better than your meter. | Use one with at least 4.5 digits, better 6.5.

### Updates
{Help > Check for updates} compares the unit and the app with the newest release. The app also looks by itself while it runs, and shows **Update** in the menu bar.

![update-app](Updates, with example versions: the app and both boards.){w=110}
| Item | Does |
|---|---|
| **Web app** | The page on the unit's card |
| **Main board** | The firmware of the unit |
| **Front panel** | The firmware of the keys and lights |
| **Update app** | Loads, checks and installs. The unit restarts for firmware |
| **Pick files** | Installs a web app you have as files |

For firmware the output must be off. Settings, calibration and recordings stay. Do not switch the unit off while it writes. While firmware is written, the POWER light is purple and the keys do nothing. If the power fails, it finishes or goes back at the next start.

### Update firmware
Open it with {Instrument > Update firmware...}. The steps are in <<update>>.

{tight}
| Item | Does |
|---|---|
| **On the unit** | What runs now |
| **New** | What the file has |
| **Choose file** | A `.pafw` file |
| **GitHub** | The newest release |
| **Main board** | Tick to install it. Ticked when the version differs |
| **Front panel** | Tick to install it. Ticked when the version differs |
| **Loader**, **Update loader** | Shown when the file has a newer loader |
| **Link** | Ethernet, or USB for the main board only |
| **Output** | On or off. **Turn off** switches it off |
| **Update** | Starts |
| **Go back** | The firmware before this one, when the unit still has it |

### Report a problem
Write what happened and what you expected. **The report** holds versions, settings and the last messages, for you to read and change. Nothing is sent by itself: **Copy report** copies it, **Open issue page** opens the page where you can paste it.

### Agent access
Lets programs on this computer connect to the desktop app, see <<agents>>.

### Keyboard shortcuts
Open it with [[?]]. Click a key and press the new one. A key that is taken says by what, and **Use here** moves it. **Reset** puts one back, **Reset all** puts back all.

### Command palette
Open it with [[Ctrl+K]]. Type a few letters of a command, choose with the arrows, run it with [[Enter]].

### What's new
What changed since you last used the app. Untick the box to keep it from opening by itself.

### About
Versions of app, engine and unit. **Copy** takes them for a question to someone.

### Reopen your work
Shown when the app closed while something was open. Tick what you want back. A recording that was cut opens to its last whole part.

### Save project
| Item | Does |
|---|---|
| **Name** | Of the file |
| **Folder** | Where. Choose a local drive for long recordings |
| **Holds** | How many recordings go in |
| **Save** | Writes it |

### Spectrum options
{tight}
| Item | Does |
|---|---|
| **Hz per line** | Finer lines need more time |
| **Window** | How the ends of the data are treated |
| **Blocks** | The average, highest or lowest of several blocks |
| **Scale** | **Amplitude** for single lines, **Density** for noise |
| **Frequency axis** | Linear, or decades |
| **Default** | All options as at the start |

### Steps from data
Shown by **From capture** and **From CSV** in the sequence editor. It lays the steps over the data and says how far they are apart. Choose how exact, then take them.

### Y scale and Tracks
Both open under their button over the plot.
{tight}
| Item | Does |
|---|---|
| **Fit** | The track follows its values |
| **Fixed** | The ends you type |
| **Max hold** | Grows with the values and does not shrink again |
| **Fit all** | All tracks follow |
| **Clear hold** | Starts **Max hold** again from now |
| **Small** | The track gets little height |
| **Medium** | Twice that |
| **Large** | The most |
| **Show Current** | Switches that track on or off |
| **Logic** | Shows the bytes of UART, I2C and SPI under the traces |
| **Load only** | Takes the current of the capacitors on OUT+ off LOW and MID. A pulse shorter than 0.1 ms shows 0.1 ms long. Near a range change the current stays as measured |
| **Added capacitance** | What you connected on the output, in µF. 0: none |
| **Min height** | No track gets lower. The plot scrolls instead |
| **Reset** | Heights as at first |

### Questions
Before something that cannot be undone, the app asks. The button says what will happen. [[Esc]] means no.

### Interface size
In the desktop app, {View > Interface size} makes everything larger or smaller. In a browser, use its own zoom.

@@ settings | Settings | Settings | reference
> Everything the unit and the app can be set to, on nine pages. Open it with [[Ctrl+,]].

![settings](Settings, page Protection.){w=140}

### How settings are saved
Changes on most pages wait until you press **Save**. **Undo** takes them back, **Cancel** closes without them. The page **Display** works at once. A grey row says why when you point at it, mostly because no unit is connected.

The unit keeps its settings when it is off. The output is always off after a start.

### Output
![settings-output](Settings, page Output.){w=124 pdf}

| Setting | Values | Does |
|---|---|---|
| **Voltage** | 0 to 15 V | The set voltage |
| **Current limit** | 0 to 3 A | The most the output gives |
| **At the limit** | Hold current, Fold back, Turn off | What the output does there |
| **Turn off after** | 1 ms to 10 s | For **Turn off**. Starts at 100 ms |
| **Remote sense** | On, Off | Holds the voltage at the sense wires. Without them it does nothing |
| **Output at power-up** | Always off | Cannot be changed |
| **Output relay** | Auto, Closed, Open | **Auto** follows the output. **Closed** needs the output on, and goes back to **Auto** when it goes off |
| **Charge first** | On, Off | Connects once the unit's own capacitor is charged |
| **Discharge relay** | Closed, Open | A load across the output. Only with the output off |
| **Auto discharge** | On, Off | Discharges at every switch-off |
| **Discharge time** | 1 to 10 s | It stops earlier under 0.5 V |
| **Discharge now** | | Starts one |

### Protection
| Setting | Values | Default | Does |
|---|---|---|---|
| **Over-voltage trip** | 0.1 to 16 V, 0: not set | 0 | Output and relay off above this |
| **Over-current trip** | 1 mA to 3.3 A, 0: not set | 0 | Output and relay off above this |
| **Trip delay** | 0 to 1 s | 5 ms | How long a value may be over before the output goes off |
| **Short guard** | On, Off | On | Off when the current stays over the limit |
| **LDO power limit** | 1 to 5 W | 5 W | Heat in the output stage, not output power. Lowers the current only at very low voltage |
| **Voltage ceiling** | up to 15.2 V | 15.2 V | The highest voltage anyone can set, also by a program |
| **Current ceiling** | up to 3.3 A | 3.3 A | The highest limit anyone can set |

### Measurement
![settings-measurement](Settings, page Measurement.){w=124 pdf}

| Setting | Values | Does |
|---|---|---|
| **Range** | Auto, Low, Mid, High | Which range measures |
| **LOW up to** | 200 to 450 µA | Where Low ends. Starts at 400 µA |
| **MID up to** | 20 to 50 mA | Where Mid ends. Starts at 20 mA |
| **Switch time** | | The longest range change since the start |
| **Readings** | 100, 10, 5 or 1 a second | How often the big figures change |
| **Hide current peak** | Off, 50, 100, 300 ms, 1 s | Shows no current for this time after each change of voltage. It hides peaks of the load too |
| **Zero** | | As **Zero current** |
| **Auto-zero at start** | On, Off | Zeroes all ranges at every start |

### Sampling
| Setting | Values | Does |
|---|---|---|
| **Rate** | 400 k to 10 | Live: points a second in the plot |
| **Averaging** | Off, Mean, Min/max | Live: what a point is |
| **Mode** | Timed, Until stopped | Recording: how it ends |
| **Record for** | up to 36 h, 20 days with means | Recording: for **Timed** |
| **Rate** | 400 kSPS or means | Recording: what is saved |
| **Averaging** | | Recording: means keep mean, lowest and highest |
| **Disk space** | | What is left |

### Display
| Setting | Values | Does |
|---|---|---|
| **Accent** | Orange, Blue, Green, Yellow | The colour of buttons |
| **Trace colours** | Standard, Colour-blind safe | Of current, voltage and power |
| **Unit of current** | Auto, A, mA, µA, nA | Fixed or as it fits |
| **Unit of voltage** | Auto, V, mV, µV | Fixed or as it fits |
| **Unit of power** | Auto, W, mW, µW | Fixed or as it fits |
| **Units for charge and energy** | C and J, or Ah and Wh | For all figures |
| **Significant figures** | 2 to 6 | Of figures in tables |
| **Statistics without a selection** | Whole, View | What **Statistics** counts |
| **Left click clears selection** | On, Off | Off: only **Delete** removes it |
| **Reset** | | The page as it was at first |
| **Done** | | Closes |

### Network
![settings-network](Settings, page Network, with the addresses over USB and Ethernet.){w=124 pdf}

| Setting | Values | Does |
|---|---|---|
| **Link** | | Speed of the cable, or **Down** |
| **Address** | DHCP, Fixed | From the router, or your own |
| **IP address** | | Type it with **Fixed** |
| **Mask** | | Type it with **Fixed** |
| **USB link**, **USB IP address** | 10.77.0.1 | Always the same |
| **Name** | poweranalyzer-xxxx.local | Works instead of the address |
| **SCPI** | 5025 | 3 programs at a time |
| **HiSLIP** | 4880 | For VISA, 2 at a time |
| **Samples** | 5026 | The raw samples, 1 at a time |
| **Console** | 5024 | The unit's own lines, 1 at a time |

!caution A wrong fixed address cuts you off. | Set it back on the unit itself, under SYSTEM and **Network**.

### Front panel
| Setting | Values | Does |
|---|---|---|
| **Brightness** | 0 to 100 % | Of the display. Starts at 60 % |
| **Logic port** | On, Off | The eight lines |
| **Direction** | Off, In, Out | Of the trigger terminal |
| **Edge in** | Rise, Fall | The edge that counts |
| **Pulse out** | Delay and width | Of the pulse it sends |

### Storage
| Item | Does |
|---|---|
| **Files** | What is on the unit's card, with size |
| **Upload** | Sends a clip for the start picture |
| **Delete** | Removes a clip. The unit's own files cannot be removed |

### System
![settings-system](Settings, page System.){w=124 pdf}

| Setting | Does |
|---|---|
| **Serial** | Of the unit |
| **Firmware** | Its version |
| **Clock** | Date and time in the unit. **Set from PC** sets both |
| **Input** | USB-C or DC input, and its voltage |
| **Export** | Saves the settings of the unit as a file. Calibration and address are not in it |
| **Import** | Loads such a file. The output goes off first |
| **Start checks** | Says whether the unit passed its checks at the start |
| **Restart unit** | Asks first. The output goes off |
| **Factory reset** | Asks first. All settings go back. Calibration stays |

@@ guide | This guide | Guide | reference
> The manual inside the app. [[F1]] opens it at whatever the pointer is on.

### Open the guide
| To | Do this |
|---|---|
| Explain a thing | Point at it and press [[F1]] |
| Explain the field you type in | [[F1]] |
| Open it where you left it | {Help > Guide}, or **F1 help** in the status bar |
| Search it | [[F1]] with the pointer on the guide, then type |

It also works over dialogs and in every window of the app.

### Guide window
![guide-f1](The guide open at the right of the window, at the section of what was pointed at.){w=150 pdf}

| Item | Does |
|---|---|
| **Back** | The section before |
| **Forward** | The one after |
| **Contents** | All chapters |
| **Search the guide** | Finds sections that hold all your words. [[Enter]] opens the first |
| **Find** | Marks a word in this chapter |
| **Panel over the window** | At the right, as wide as you drag it |
| **Tab of the bottom panel** | Beside the other tabs |
| **Own window** | For another screen |
| **Close the guide** | [[Esc]] |

**Show me** puts a frame around the real control for a few seconds. Click a picture to see it in full size.

### On the unit's own page
The text is loaded from the unit when you open the guide for the first time, and the pictures of a part when you open the part. It needs no internet.
