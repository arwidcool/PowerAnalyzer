@@ setup | Set up the unit | Set-up | tutorial
> You'll power the unit, bring it onto the network and open the app. It takes about ten minutes and needs no software on your computer.

### What you need
- A USB-C charger with 20 V at 3 A, or a 24 V supply for the DC input.
- A network cable to your router or switch.
- A computer or a phone with a current browser.

!caution The charger decides. | A charger without 20 V at 3 A cannot start the output. The unit reports *"USB-C power refused"*.

### Power
1. Connect the charger to the USB-C socket, or 24 V to the DC input.
  => The POWER light pulses green slowly: ready.
2. Press POWER.
  => The light turns blue, then steady green. The display shows the start picture, then the home page.
  !! The light is red | The input is outside 17 to 25.5 V. Check the supply.

The colours of the light are in <<unit#The POWER light>>.

### Network
1. Connect the cable to the network socket.
2. On the unit, press SETUP, then SYSTEM, and open **Network**.
  => **Link** says **100 Mbit, full**, and **IP address** has the address your router gave.
3. Type that address in a browser on the same network.
  => The app opens. The left end of the status bar says **Link Ethernet**.
  !! The browser finds nothing | Read the address on the unit: Setup, System, Network. Then see <<trouble#No connection>>.

To give the unit a fixed address, see <<settings#Network>>.

### Desktop app or web app
%goal Both are the same app. The unit carries the web app on its memory card, so any browser on the network can open it.
| | Web app | Desktop app |
|---|---|---|
| **Install** | Nothing | Once |
| **Find units** | It belongs to the unit it came from | Finds units on the network |
| **Recordings** | Saved as downloads | Written to disk as they come |
| **Works from scripts** | Python and SCPI go to the unit directly | Also command line and agents |

@@ t-first | Your first measurement | First measurement | tutorial
> You'll power a device, read its current and save the figures. About ten minutes. Without a unit, pick **PowerAnalyzer Demo 0** in step 1 and follow along.

![first](What you have at the end: the output is on, the plot runs, and the statistics fill.){w=124}

### Connect and set the limits
1. Open {Instrument > Connect...}, pick your unit and press **Connect**.
  => The name of the unit is at the top, and the plot starts to move.
2. Look at the big button at the top left. It must say **Output on**, which means the output is off now.
3. Press **Limit** over the current. Type `100 mA` and press **Set**.
  => **Limit** shows **100.0 mA**.
4. Press **Set** over the voltage. Type `3.3` and press **Set**.
  => **Set** shows **3.3000 V**. The output is still off.

![setwin](The set window. The value takes effect with Set, not while you type.){w=52}

!tip Limit first. | The limit protects your device when you wired it wrong. Set it a little over the highest current you expect.

### Switch on
1. Connect the device: plus to plus, minus to minus.
2. Press **Output on**, or [[Ctrl+O]] to switch off again at any time.
  => The box under the button says **CV**: the unit holds the voltage.
  !! CC | The device takes the whole limit. Check the wiring, then raise the limit if the device needs it.
3. Watch the current for a few seconds. A device that starts draws a peak first and settles after it.

### Read it
1. Press **Statistics** in the left pane.
  => The mean current of everything since you connected, with lowest and highest.
2. Press **Reset all** under the figures to start them again. The arrow on a figure starts that one.
3. Press [[Space]] to pause the plot. Turn the wheel over it to zoom in.
  => Zoomed in far enough you see every single sample, 2.5 µs apart. [[Space]] goes on.

### Save the figures
1. Press **Copy** under the statistics.
  => *"Statistics copied."* Paste them in a table or a note.
2. Press **Output off** before you unplug the device.

You can now set a voltage safely, switch it on and read what flows. Next, <<t-sleep::measure sleep current>>.

@@ t-sleep | Measure sleep current | Sleep current | tutorial
> You'll measure what a device draws while it sleeps, separate that from its pulses, and turn both into a battery life. About ten minutes, also with the demo.

### Prepare
1. Start from a running measurement, as at the end of <<t-first>>.
2. Turn the output off. Take the device off the posts if you can.
3. Press **Zero current**, or [[Z]].
  => *"All ranges zeroed."* The status bar shows the zero is set.
  !! The button is gray | There is a fault, or a zero is running. Hover over it. It says why.
4. Connect the device and turn the output on.

!note Why zero. | In the Low range a leftover of some nanoamperes is part of the reading. Zero takes it off. Zero again when the room or the unit has warmed up.

### Look at sleep alone
1. Press **20 s** over the plot.
  => Several pulses, with the sleep between them.
2. Look at **Sleep** under the current readout.
  => The current between the pulses on screen. With the demo it is about 4.2 µA.
3. Press **Log I** over the plot.
  => The current axis runs in decades. Sleep and pulses are both readable.
4. Zoom into the flat part between two pulses, then drag over it.
  => **Selections** shows its mean. It matches **Sleep**.

![sleeplog](The demo on a log axis: 4.2 µA of sleep, and pulses up to 118 mA in the same picture.)

### See which pulse costs the most
1. Open **Pulses** at the right.
  => A card for each kind of pulse with its peak, length and charge, and one for the sleep between.
2. Read the percentages. They say what part of the charge each one takes.
  => With the demo, **Pulse 1** takes about 86 %. Sleep takes 1 %.

So for this device a shorter pulse helps far more than a lower sleep current.

### Turn it into battery life
1. Open **Battery** at the right.
2. Type the **Capacity** of the cell, 220 mAh for a CR2032.
  => **Battery life** shows the days with the load as it is.
3. Under **Change**, make **Pulse 1 every** longer.
  => The time after **Change** shows what the longer interval buys.

![battcard](Battery life from the measured pulses. Change shows a plan next to it.){w=56}

You can now say where the charge goes and what a change is worth. To keep the evidence, <<t-record::record and export>>.

@@ t-record | Record and export | Record | tutorial
> You'll record every sample for ten seconds, measure one part and export it. About ten minutes, also with the demo.

### Record
1. At the top right, set the first box to **Timed** and type `10 s`.
2. Leave the rate at **400 kSPS**.
  => The hint on it says that every sample is saved.
3. Press **Record**, or [[F5]].
  => The button counts the time. The recording opens in its own tab when it is done.

![rectab](A recording in its own tab. The Record tab at the right holds its figures.)

### Measure a part
1. Turn the wheel over a pulse until it fills the plot.
2. Press the button with the two lines at the top of the plot, then click at the start of the pulse. That is cursor **A**.
3. Hold [[Shift]] and click at its end. That is cursor **B**.
  => **Cursors** at the right shows the time between them and the current and voltage at both.
4. Now drag from start to end.
  => A band stays on the plot. **Selections** shows its mean, peak, charge and energy.
5. Press **+ Save selection**.
  => It gets a name and stays in the list.

!tip Exact edges. | [[S]] turns on **Snap**. Cursors and edges then jump to the nearest step of the current.

### Export
1. Press **Export** at the top right, or [[Ctrl+E]].
2. Choose **CSV, averaged** for a spreadsheet, or **Raw samples, .pacap** to keep everything.
3. For CSV, choose **Shown**, **Whole record** or **A to B**, and which columns to write.
4. Press **Export**.
  => The file is saved. The dialog told you its size before.

A `.pacap` file opens again here with everything in it, also on another computer.

![export](Export. The size is next to each format.){w=88}

@@ t-trigger | Catch an event | Trigger | tutorial
> You'll let the unit wait for a pulse and catch each one with what happened before it. About five minutes, also with the demo.

### Set the condition
%show trigger
1. Press **Trigger** at the top right.
  => The **Trigger** tab opens at the bottom.
2. Under **Condition**, set **Source** to **Current**, **Type** to **Edge** and **Edge** to **Rise**.
3. Type `50 mA` as **Level**.
  => A line at 50 mA crosses the current track.

### Set the window and arm
1. Under **Capture**, set **Mode** to **Single**.
2. Set **Length** to `40 ms` and **Before trigger** to `20 %`.
3. Press **Arm**.
  => The trigger waits. At the next pulse a new tab opens with 8 ms before the trigger point and 32 ms after it.

![trigdock](The Trigger tab: the condition, the capture and the trigger socket.)

### Catch many
1. Set **Mode** to **Normal** and press **Arm** again.
2. Open **Captures** at the bottom and let it run for a while.
  => One row for each catch, with peak, charge and lowest voltage. The plot beside it lays them over each other.
3. Press **Arm** once more to stop.

![captures](Captures of the demo pulse, one over the other.)

You can now catch what you cannot watch for. To act on a bad one, see <<do-automate#Raise an alarm when a limit is passed>>.

@@ concepts | How it measures | How it measures | explanation
> Seven ideas that explain most of what you see on the screen. Read them once and the figures make sense.

### Constant voltage and constant current
The unit holds one of two things. As long as the device takes less than the ^^current limit^^, the unit holds the voltage: ^^CV^^. When the device wants more, the unit holds the current at the limit and the voltage falls: ^^CC^^. The box under the output button shows which.

What happens at the limit is your choice: hold it, fold the voltage back, or switch off. See <<do-output#Choose what happens at the current limit>>.

### Three ranges
%show ranges
A single range cannot show 5 µA and 3 A. The unit has three and picks the finest one that fits, thousands of times a second if needed.

| Range | Up to | For |
|---|---|---|
| ^^LOW^^ | 400 µA, set 200 to 450 µA | Sleep |
| ^^MID^^ | 40 mA, set 20 to 50 mA | A processor at work |
| ^^HIGH^^ | 3 A | Radio, motors, charging |

With **Auto** on, you do not have to think about it. A fixed range is useful when you want no range changes at all in a record, for example to compare noise. A reading over the end of a fixed range is marked, not guessed.

!note The change itself. | For some microseconds at a range change nothing can be measured. The app joins the line across that gap. **View**, **Tracks**, **Not measured** marks it. Nothing is lost.

### Zero
%show zero
Every amplifier reads a little when nothing flows. The unit takes that off for each range from three sources: its calibration, the zero at each start, and **Zero current** when you press it. In the Low range this matters. In the High range it rarely does.

Zero with the output off and all three ranges are set. Zero with the output on and the current you see becomes 0, which hides the current of a fixed load. That one is not saved, and pressing the button again takes it back.

### The capacitor of the unit
A supply needs a ^^capacitor^^ at its output, here 44 µF. It takes current when the voltage rises and gives it back when the voltage falls. The current that charges it is not your device's, so the app takes it off. What stays is the current of the device.

After a large step of the voltage the capacitor keeps creeping for some seconds. The status bar says **Settling** for 5 s. Read currents under a microampere after that.

### Samples, readings and points
| Word | What it is | How many |
|---|---|---|
| ^^Sample^^ | One value of the converter | 400,000 a second for current, 200,000 for voltage |
| ^^Reading^^ | The big number, a mean over its time | 1 to 100 a second |
| ^^Point^^ | What the plot draws per column when zoomed out | As many as fit |

Zoomed in, the plot draws every sample. Zoomed out, a column holds many, and **Averaging** says which is drawn: their mean, their lowest and highest, or all. Statistics always come from the samples, never from what is drawn.

### Charge and energy
^^Charge^^ is current added up over time. It is what a battery holds. ^^Energy^^ is power added up over time. It is what a converter passes on. For battery life at a steady voltage, charge is enough. Across a converter, compare energy.

1 mAh is 3.6 C. Switch between them in <<settings#Display>>.

### Live and recorded
The app keeps the last minutes of the live signal in memory, so you can pause and look back. A ^^recording^^ is a file of its own that stays. **Keep last 30 s** turns what you have seen into one afterwards.

@@ tour | The window at a glance | The window | explanation
> Where things are, so you know which chapter to open. Two minutes.

![tour](The window: menus, instrument bar, the panes left and right, the plot, the bottom panel and the status bar.)

### The seven areas
| Area | What it is for | More |
|---|---|---|
| **Menu bar** | Every command, the layout and the notices | <<menus>> |
| **Instrument bar** | Output, set values, readings, range, record | <<bar>> |
| **Left pane** | The settings of the output, and statistics | <<left>> |
| **Plot** | Live signal and recordings, one tab each | <<plot>> |
| **Right pane** | Results: pulses, battery, totals, selections | <<right>> |
| **Bottom panel** | Analysis, trigger, logic lines and logs | <<analyze>> |
| **Status bar** | Link, rates, losses, faults | <<status>> |

### Make it yours
- Drag the edge of a pane to resize it. Double-click puts it back.
- The arrow on a pane sends it to the edge. Press its name and it slides out over the plot.
- The square with an arrow gives a pane its own window, for a second screen.
- **Layouts** at the top right has ready arrangements for the bench, sleep current, battery and logic.

All of it is in <<layout>>.

### Three ways to every command
The menus show everything. [[Ctrl+K]] opens the command palette: type a few letters of what you want. Keys are fastest, and [[?]] lists them.
