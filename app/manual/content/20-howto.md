@@ tasks | Find a task | Tasks | lookup
> Look for the verb you have in mind. Each line leads to its steps.

%gen tasks

@@ do-output | Power a device | Power a device | howto
> Set, switch and protect the output.

### Set the voltage
%syn volt, supply voltage, change the voltage, slider
%goal Set what the output holds, from 0 to 15 V.
1. Press **Set** over the voltage, type a value and press **Set**.
  => The new value is beside **Set**. With the output on, the voltage readout follows.
2. For a small change, drag the slider under the voltage, or drag the voltage line in the plot.
![tf-set](**Set** over the voltage and **Limit** over the current.){w=110 pdf}

%result The value stays when the output is off and is used at the next **Output on**.
%ifnot
| **Set** does not take the value | It is over 15 V, over the **Max voltage** of the device in **Unit**, or over the **Voltage ceiling** |
| The voltage is lower than set | The box says **CC**: the device takes the whole current limit |
| The voltage reads right here and low at the device | <<do-output#Correct for the drop in the leads>> |
%see <<bar#Voltage>>, <<sequence>>

### Set the current limit
%syn maximum current, compliance, amps
%goal Cap what the device can draw, up to 3 A.
1. Press **Limit** over the current and type a value, `250 mA` or `1.2 A`.
2. Press **Set**.
%result At the limit the unit does what **At the limit** says.
%ifnot
| The device does not start | Its first peak is over the limit. Raise the limit, or watch the start with <<bootruns>> |
| The limit cannot go higher | A **Max current** is set for the device, or a **Current ceiling** in the settings |

### Choose what happens at the current limit
%syn fold back, foldback, trip, short circuit, hold current
%goal Decide between holding the current, lowering the voltage and switching off.
1. Open {Instrument > Settings...} and the page **Output**.
2. Under **At the limit**, choose one of three, then press **Save**.
| Choice | What the unit does | Good for |
|---|---|---|
| **Hold current** | Holds the limit and lets the voltage fall | Slow starts, large capacitors |
| **Fold back** | When the voltage falls under about 1 V, lowers the current to 100 mA and tries again each second | Wiring that may short |
| **Turn off** | Switches the output off after the set time, 1 ms to 10 s | Devices that must not run half-powered |
%result At the limit the box under the output button says **CC**. On the unit the field beside the current is **LIMIT**, **FOLD AT** or **OFF AT**.
%see <<settings#Output>>

### Correct for the drop in the leads
%syn remote sense, 4-wire, Kelvin, cable drop, voltage at the device
%goal Hold the voltage at the device, not at the posts.
%before The output is off. You need two thin wires to the sense connector.
![hw-sense-full](Sense wires at the device, on the same two points as the supply wires.){w=118 pdf}

1. Connect the sense wires to plus and minus at the device itself.
2. Turn on **Remote sense** in the left pane, tab **Output**.
3. Turn the output on.
%result The voltage readout is the voltage at the device. It stays there when the current changes.

The posts stand higher by the drop in the leads. Set the over-voltage trip at least 0.1 V over the set voltage plus that drop.

%ifnot
| *"Sense"* as a fault | The drop is over the limit. The unit went back to its own posts. Use shorter or thicker leads, then turn it on again |
| The voltage at the device is low, no fault | A sense wire is off. The unit then holds the voltage at its own posts. Check the wires |

### Limit the output to what the device can take
%syn device under test, protect, max voltage, absolute maximum
%goal Make a wrong entry harmless.
1. Open **Unit** in the left pane.
2. Type a name, a **Max voltage** and a **Max current**.
%result A higher value is refused: *"5.000 V is above this device's 3.600 V limit."* If the unit was already set higher, a card offers **Use safe values**. A sequence above the limits and a trigger pulse that would switch on above them count too.
%see <<left#Unit>>

### Empty the device before the next start
%syn discharge, bleed, residual voltage, power cycle
%goal Pull the output to 0 V, so the next start is a clean one.
!warning No batteries. | Never discharge with a battery on the posts.
1. Turn the output off.
2. Press **Discharge now** in the left pane, tab **Output**.
3. To do it at every switch-off, turn on **Auto discharge**.
%result The voltage readout goes to 0 V. It stops by itself at 0.5 V or after the set time, 10 s at most.
%ifnot
| **Discharge now** is grey | The output is on |
| *"Discharge timeout"* | Another supply or a large capacitor holds the voltage up. Remove it |

### Charge the unit's capacitor before the device connects
%syn charge first, inrush, soft start, contact spark
%goal Keep the unit's own charging current out of the first peak.
1. Turn on **Charge first** in the left pane, tab **Output**.
2. Turn the output on.
%result The output relay closes once the unit's own capacitor is at the set voltage. The first peak is then your device's.
%see <<concepts#The capacitor of the unit>>

### Switch off fast
%syn stop, emergency, off
%goal Take the power away at once.
1. Press [[Ctrl+O]], **Output off**, or OUTPUT on the unit.
2. On the unit, holding the knob for 1.5 s switches off too, from any page.
%result The relay opens.

@@ do-measure | Measure current | Measure | howto
> Get a figure you can trust, from microamperes to amperes.

### Measure sleep current
%syn standby, quiescent, idle current, leakage, microamps, nanoamps
%goal Read a small steady current with nothing else in it.
%before Zero with the device off the posts, see <<do-measure#Zero the current>>.
1. Turn the output on and wait until the device sleeps.
2. Set the window to **20 s**.
3. Read **Sleep** under the current. Or drag over a flat part and read **Mean I**.
%result The mean of thousands of samples. Longer spans give steadier figures.
%ifnot
| The figure drifts for some seconds after a change of voltage | The unit's capacitor still settles. Wait for **Settling** to go, then a few seconds more |
| The range changes all the time | The device pulses. Measure between the pulses |
| Two measurements differ by some nanoamperes | Zero again. Temperature moves the zero |
%see <<t-sleep>>, <<concepts#Zero>>

### Zero the current
%syn tare, null, offset, auto-zero, calibrate zero
%goal Take off what the unit reads when nothing flows.
1. Turn the output off. Take the device off if you measure under 1 µA.
2. Press **Zero** beside the big figures, or [[Z]].
%result *"All ranges zeroed."*
%ifnot
| *"Zero stopped"* with a reason | The output or a relay changed meanwhile. Press it again |
| *"Current zeroed in all ranges. Not saved."* | The output was on, so what flows now counts as 0. Press **Zeroed** to undo it, turn the output off and zero again |
%see <<bar#Zero and calibrate>>, <<dialogs#Calibrate current>>

### Calibrate with a multimeter
%syn adjust, adjustment, calibration, reference meter, DMM, accuracy
%goal Make the unit as right as your meter.
%before A multimeter with DC volts and DC amps, three leads, and three resistors: 10 kΩ 0.25 W, 100 Ω 0.25 W, 10 Ω 10 W. Let the unit run for 20 minutes.
1. Choose {Instrument > Calibrate...}.
2. Choose how the meter is read, and the load. Press **Next**.
3. Press **Save and start**. Keep the file with the old calibration.
4. Connect the wires as in the picture. Press **Wires are ready**.
5. Type what the meter shows and press [[Enter]]. A connected meter does this by itself.
6. Follow the pictures to the end. Move wires only while the window says *"Output is off. You can change the wires."*
7. Compare **Before** and **After**, and press **Save**.
![calibrate](The first wires: COM to the black post, V to the red post.){w=120}

%result *"Calibrated"*. The unit keeps it.
%ifnot
| *"The posts are shorted"* | The red lead is in an amps socket. Move it to V |
| *"No current flows"* | The dial is not on amps, a lead is in the wrong socket, or the fuse in the meter is blown |
| *"Plus and minus are swapped"* | Swap the two leads |
| *"Too far off"* | The meter is in another range, or you read mV for V |
| *"Is the meter right?"* | One of the first voltages is far from the unit. Check the meter, then press **Next** again |
| *"Worse than before"* | Press **Keep the old one**. Check the meter and the wires |
| *"Update the main board first."* | The firmware is older. See {Help > Check for updates} |
%see <<dialogs#Calibrate>>, <<dialogs#Calibrate current>>

### Hold one range
%syn fixed range, manual range, auto range off
%goal Stop the unit from changing ranges.
1. Press **LOW**, **MID** or **HIGH** under **Range**.
2. Press **Auto** to give the choice back.
![hm-range](The ranges, with **Auto** and **Zero**.){w=80 pdf}

%result The range stays, also in a recording.
%ifnot
| *"Range Low changed to High: over 0.25 A."* | The unit protects its small range. Fix **HIGH** for this load |
| The readout says **Over range** | The current is over the end of the fixed range. The value is not measured |

### Find the peak current
%syn maximum, inrush, spike, highest
%goal Know the highest single sample.
1. Press the round arrow beside **Max** to start it again.
2. Let the device run through what it does.
3. Read **Max** under the current. For one pulse, drag over it and read **Max I**.
%result The highest sample, 2.5 µs long.
%see <<plot#Peaks above the scale>>

### Compare two devices or versions
%syn A/B, before and after, regression, difference
%goal See what a change did to the current.
1. Record the first one with <<do-record#Record for a set time>>. Record the second one the same way.
2. Open **Recordings** at the bottom of the right pane.
3. Press **Overlay**, then **Align by drag** and slide one over the other in the plot.
%result **Change** shows the difference in charge against the recording on screen.
%see <<recordings#Compare recordings>>

### Measure only one part of a program
%syn GPIO marker, code section, sync with firmware
%goal Tie the current to what the code does.
1. Connect a pin of your processor to a logic line, and its supply to VCC_EXT.
2. In **Logic**, choose the bus that has this line, then press **Read**. <<logic#Which pin is which>> has the lines.
3. Set the pin high while the part of interest runs.
4. Under **Lines**, click the line where it is high.
%result Its charge and mean.

@@ do-record | Record and share | Record | howto
> Keep what you measured, and pass it on.

### Record for a set time
%syn save, log, capture, timed
%goal Save every sample for a number of seconds.
1. Choose **Timed**, type the time and leave **400 kSPS**.
2. Press **Record**, or [[F5]].
%result A tab of its own when the time is over. In the web app the file goes to your downloads.

### Record until you stop it
%syn open end, manual
%goal Save without knowing the length.
1. Choose **Until stopped** and press **Record**.
2. Press **Stop**.
%ifnot
| *"Disk write failed. Recording stopped."* | The disk is full. What came before is saved |
| *"Long recording: saved in parts. Allow multiple downloads."* | Say yes to the browser, or the later parts are lost. The parts open as one |

### Record for days
%syn long term, means, data logger, low rate
%goal Follow a device for up to 20 days in a small file.
1. Click the rate until it says **1 k**, **10 k** or **100 means**.
2. Set the time, `3 d`, and press **Record**.
%result A row for each block with mean, lowest and highest. Every sample would fill about 260 GB a day.
%see <<files#Recordings of means>>

### Keep the last 30 seconds
%syn retroactive, missed it, history, go back
%goal Save the last 30 seconds after the fact.
1. Press **Keep last 30 s** over the plot.
%result A recording with every sample of the last 30 s.

### Record a start from power-on
%syn boot, switch-on, from zero
%goal Catch a device from the first microsecond.
%before The output is off.
1. Press the small arrow beside **Record** and choose **Record from power-on**.
%result The recording starts, then the output goes on. The start of the output is time 0.
%see <<bootruns>>

### Export to a spreadsheet
%syn CSV, Excel, table, text
%goal Get the values as text.
1. Open the recording and press **Export**.
2. Choose **CSV, averaged** and a block length, 1 ms for most jobs. A spreadsheet holds about a million rows.
3. Choose the part and the columns, then press **Export**.
%see <<dialogs#Export>>

### Make a report
%syn HTML, share, send, document
%goal One file with plot, totals, checks and set-up.
1. Open the recording and choose {Analysis > Recording report}.
2. Press **Save as HTML**.
%result A page that opens in any browser, without this app.

### Save everything as a project
%syn workspace, session, project file
%goal Keep recordings, layout and settings of a job together.
1. Choose {File > Save project}, or [[Ctrl+S]].
%result A `.paproj` file. Opening it brings back the recordings, notes, selections, checks and the layout.
%see <<files#Projects>>

@@ do-analyse | Find out what the current means | Analyse | howto
> From a curve to an answer.

### Estimate battery life
%syn how long, runtime, capacity, mAh, lifetime
%goal Turn a measured load into days.
1. Measure or open a recording that shows whole cycles of the device.
2. Open **Battery** in the right pane and type the **Capacity**.
3. Set **Self discharge** and **Margin** for a careful figure.
4. For a voltage that falls, choose the chemistry under **Voltage curve**.
%result **Battery life** in hours, days or years.
%ifnot
| It says nothing | No pulses are found. Type the two states by hand in **Active/Sleep** |
%see <<right#Battery>>, <<right#Active/Sleep>>

### See what a change would save
%syn what if, optimise, sleep longer, interval
%goal Try a plan before writing the code.
1. In **Battery**, change **Pulse 1 every** or **Sleep current** under **Change**.
%result The new life stands beside **Change**. Nothing in the measurement changes.

### Find out where the charge goes
%syn budget, breakdown, which pulse, share
%goal See the share of each kind of pulse.
1. Open **Pulses** at the right.
2. Read the bar on each card.
3. Press **Next** and **Previous** to look at the single ones.
%see <<right#Pulses>>

### Count the pulses in a stretch
%syn number, how often, period
%goal Know how often something happens and how regular.
1. Open **Pulses** in the group **Analyse** at the bottom and press **Each**.
2. Set **Pulses above** if too many or too few are found.
%result One row for each pulse with start, length, peak and charge.

### See how long the current is above a value
%syn distribution, histogram, time above, percent
%goal Size a battery or a regulator.
1. Open **Histogram** in the group **Analyse**.
2. Choose **Time above**.
%result The share of time the current is over each value.

### Look for a ripple or a clock
%syn frequency, FFT, spectrum, hum, noise
%goal Find a frequency that does not belong there.
1. Open **Spectrum** in the group **Analyse**.
2. Choose **Current** or **Voltage**, then the top frequency.
3. Read the strongest lines at the side.
%ifnot
| 50 or 100 Hz stands out | Mains, often from the charger or the bench. Compare with the device off |

### Calculate a trace of your own
%syn formula, resistance, power, custom
%goal Plot something that is not measured directly.
1. Open **Math** in the group **Analyse**.
2. Type a formula, `R = V / I`, and press [[Enter]].
%result A track of its own under the others.
%see <<analyze#Math>>

@@ do-logic | Read and send logic signals | Logic signals | howto
> See what your device says while you measure, and start or mark things with a pulse.

### Read a bus
%syn logic analyzer, serial, decode, protocol, UART, I2C, SPI
%goal See the bytes under the current that they cost.
%before The table <<logic#Which pin is which>> says where each wire goes. VCC_EXT needs 3.3 to 5.5 V from your board.
1. Open **Logic** at the bottom and press **Decode**.
2. Press **UART**, **I2C** or **SPI**.
3. Press **Read**.
%result The signals, the bytes under them, and a list of messages.
%ifnot
| **Nothing changes** | No supply on VCC_EXT, no GND, or a wire on the wrong pin |
| The bytes are wrong | **Speed**, **Frame** or **Mode** does not match your device |
| **Errors** counts up | Press it, then click a row to see the place |
%see <<logic#Decode>>

### Measure the length of a pulse
%syn pulse width, frequency, period, edge, duty
%goal Read the time between two edges.
1. In **Logic**, press **Lines** and read the bus the line belongs to.
2. Point at the line.
  => The time at that level, the period and the frequency, to one sample of 2.5 µs.
3. Click to select that time.
%result The card over the plot has its charge and mean current.

### Set a pin high, low or give a pulse
%syn GPIO, output pin, reset the device, wake up
%goal Drive a pin of your device.
!caution Two outputs on one wire damage each other. | Make sure that your device does not drive that pin.
1. In **Logic**, press **Lines** and turn on **Port**.
2. Press **Output** on the line.
3. Press **High** or **Low**, or **Pulse**. Its length is at the left.
%result The line stays as set until **Input**, or until the port is off.

### Start or stop a recording with a pulse
%syn trigger in, external trigger, gate, sync
%goal Let another instrument or your device say when.
%before The pulse is 3.3 or 5 V high and goes to the trigger terminal.
1. Open **In/Out** in the left pane and press **In**.
2. Choose the **Edge**.
3. Turn on **Recording** and choose **Start**, **Stop** or **In turn**.
%result **Pulses in** counts each one. The recording starts some ms after it, and the unit keeps the exact time.
%see <<left#In/Out>>

### Trigger on a logic line
%syn trigger on pin, D0, edge
%goal Catch the current around an edge of a line.
1. Open **Trigger** and choose the line as **Source**.
2. Choose the **Edge** and press **Arm**. The line is read from then on.
%result Each edge gives a capture. The card says what fired last.
%see <<capture#Trigger>>

### Send a pulse out
%syn trigger out, sync out, scope trigger
%goal Start a scope or another instrument from the unit.
1. Open **In/Out** in the left pane and press **Out**.
2. Set **Width**, and **Delay** when it should come later.
3. Choose what sends it under **Send on**, or press **Send pulse**.
%result A pulse of 3.3 V on the trigger terminal.

@@ do-automate | Automate | Automate | howto
> Let the unit do it, once or a thousand times.

### Step the voltage by a plan
%syn sequence, profile, brown-out, ramp, waveform
%goal Play steps, ramps and waves on the output.
1. Choose {Capture > Sequence editor}.
2. Press **Add step** for each part and set shape, voltage and time.
3. Press **Run sequence**.
![ha-menu](The Capture menu has the sequence, the sweep and repeat start-up.){w=27 pdf}

%result The unit times it, down to 250 µs a step. The output goes off at the end unless you chose **Stay on**.
%see <<sequence>>

### Measure a current against voltage curve
%syn I/V, IV sweep, diode, LED, regulator
%goal One point per voltage.
1. Choose {Capture > I/V sweep}.
2. Set **Start**, **Stop**, **Step** and a careful **Current limit**.
3. Press **Start sweep**.
%result The curve and a table. **Save CSV** keeps them.
%see <<sweep>>

### Start a device a hundred times
%syn boot test, repeat, reliability, statistics, cold start
%goal Find the one start that differs.
1. Choose {Capture > Repeat start-up...}.
2. Set **Runs** up to 100, the **On time** and the **Off time**.
3. Press **Start**.
%result All starts over each other, and the odd one is marked.
%see <<bootruns>>

### Run from a simulated battery
%syn battery emulator, empty battery, brown-out
%goal See how a device behaves as its battery empties.
%before No real battery is connected. The output of the unit plays the battery.
1. Press **Set** over the voltage and choose **Battery**.
2. Pick a chemistry, cells and the charge to start from.
3. Press **Start battery**.
%result The voltage falls with the charge drawn, and dips under load.
%see <<battrun>>

### Raise an alarm when a limit is passed
%syn check, pass fail, limit, alarm, notify
%goal Let the app watch while you do something else.
1. Open **Checks** in the group **Capture** and press **Add check**.
2. Choose what to check and type the limit.
3. Turn on what a fail does: **Sound**, **Save last 30 s**, **Stop recording** or **Output off**.
%result Each check says **Pass** or **Fail**. **Go to fail** shows the place.
%see <<capture#Checks>>

### Test in a script
%syn Python, pytest, CI, automation
%goal Fail a build when the sleep current goes up.
1. Install the package, see <<python>>.
2. Set the voltage and limit, record, and compare the mean.
%see <<python#Tests>>

@@ do-window | Arrange the window | Arrange | howto
> Fit the app to the job and the screen.

### Pick a ready layout
%syn view, workspace, preset
%goal The right panels for a job in one click.
1. Open the layout list at the top right, beside **Layout**.
2. Choose **Bench**, **Sleep current**, **Battery** or **Logic**.
![hw-layout](The layout list and **Layout**, at the top right.){w=100 pdf}

%result **Default** brings your own back.

### Move panels and tabs
%syn customize, rearrange, drag, hide
%goal Put things where you look for them.
1. Press **Layout**.
2. Drag a section or a tab to its new place, or click its handle for a menu.
3. Press **Done**.
%see <<layout#Arrange>>

### Use two screens
%syn second monitor, detach, pop out, own window
%goal The plot on one screen, the controls on another.
1. Press the square with the arrow on the plot, a pane or the bottom panel.
2. Drag the new window to the other screen.
3. Close it to put the part back.
%ifnot
| *"Window blocked. Allow pop-ups for this page."* | Allow them for this address in the browser |

### Read the figures from across the room
%syn big numbers, monitor, large display
%goal Large figures in a small window.
1. Press **Monitor**, or [[Ctrl+M]].
2. Press **Edit** to choose what it shows.
%see <<monitor>>

### Change the look
%syn theme, dark, light, colour, contrast, accent
%goal Colours that suit the room and your eyes.
1. Choose {View > Theme} and one of **Dark**, **Graphite**, **Slate**, **Grey** and **Light**.
2. For accent and traces, open **Display** in the settings. **Colour-blind safe** changes the traces.

### Make a key for a command
%syn shortcut, hotkey, rebind
%goal A key for what you do most.
1. Press [[?]].
2. Click the key beside a command and press the new one.
%result It works at once. F1 always opens this guide.
%see <<keys>>
