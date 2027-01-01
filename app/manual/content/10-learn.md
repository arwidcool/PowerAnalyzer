@@ setup | Set up the unit | Set-up | tutorial
> You'll power the unit, bring it onto the network and open the app. It takes about ten minutes and needs no software on your computer.

**You will learn** to power the unit and to open the app over the network or USB.

![hw-need-full](The unit and what you need beside it.){w=174 pdf}

### What you need
| Thing | What it must be |
|---|---|
| **The unit** | With its microSD card inside |
| **Power** | A USB-C charger with 20 V at 3 A or more. The full instrument also takes a mains cable, see <<power>> |
| **Network** | A cable to your router or switch, or a USB cable to the computer |
| **Computer or phone** | With a current browser |
| **Wires** | Two for the device you power, with plugs for 4 mm posts |

!caution The charger decides. | A charger without 20 V at 3 A cannot start the output. The unit reports *"USB-C power refused"*.

### Power
![hw-usbc-full](The charger goes to the USB-C socket at the left side.){w=104 pdf}

1. Connect the charger to the USB-C socket.
  => The POWER light pulses green slowly: ready.
2. Press POWER.
  => The light stays green. The display shows the start picture, then the home page.
  !! The light is red | The input is under 17 V or over 26 V. Check the supply.

![panel-home](The home page on the unit, here with the output on.){w=84}

The colours of the light are in <<unit#The POWER light>>.

### Network
![hw-net-full](Ethernet to the router, or USB-B to the computer.){w=132 pdf}

1. Connect the cable to the network socket.
2. On the unit, press SETUP, then SYSTEM, and open **Network**.
  => **Link** says **100 Mbit, full**, and **IP address** has the address your router gave.
3. Type that address in a browser on the same network.
  => The app opens. The left end of the status bar says **Link Ethernet**.
  !! The browser finds nothing | Read the address on the unit: Setup, System, Network. Then see <<trouble#No connection>>.

![connect](Connect, in the app. The unit is in the list, or you type its address.){w=100}

To give the unit a fixed address, see <<settings#Network>>.

### Over USB
With a USB cable and no network, the unit shows up as a network adapter. Open `http://10.77.0.1` in the browser.

### Desktop app or web app
%goal Both are the same app. The unit carries the web app on its memory card, so any browser on the network can open it.
| | Web app | Desktop app |
|---|---|---|
| **Install** | Nothing | Once |
| **Find units** | It belongs to the unit it came from | Finds units on the network |
| **Recordings** | Saved as downloads | Written to disk as they come |
| **Works from scripts** | Python and SCPI go to the unit directly | Also command line and agents |

### If your screen does not match
| You see | Why | Do this |
|---|---|---|
| The POWER light stays dark | No supply | Check the charger and its cable |
| *"USB-C power refused"* | The charger has no 20 V at 3 A | Use a stronger charger |
| The browser finds nothing | Another address, or another network | Read the address on the unit under **Network** |

### What you did
- Powered the unit and switched it on
- Found its address
- Opened the app from the unit

@@ t-first | Your first measurement | First measurement | tutorial
> You'll power a device, read its current and save the figures. About ten minutes. Without a unit, pick **PowerAnalyzer Demo 0** in step 1 and follow along.

| You need | You will learn |
|---|---|
| A unit, or the demo | To set a limit and a voltage |
| A device and its supply voltage | To switch on and read the current |

![first](What you have at the end: the output is on, the plot runs, and the statistics fill.){w=124}

### Connect and set the limits
1. Open {Instrument > Connect...}, pick your unit and press **Connect**.
  => The name of the unit is at the top, and the plot starts to move.
2. Look at the big button at the top left. It must say **Output on**, which means the output is off now. The demo starts with its output on: press **Output off**.
3. Press **Limit** over the current. Type `200 mA` and press **Set**.
  => **Limit** shows **200.0 mA**.
4. Press **Set** over the voltage. Type `3.3` and press **Set**.
  => **Set** shows **3.3000 V**. The output is still off.

![setwin](The set window. The value takes effect with Set, not while you type.){w=52}

![tf-set](The bar before switching on: 200 mA limit, 3.3 V set, output off.){w=110 pdf}

!tip Limit first. | The limit protects your device when you wired it wrong. Set it a little over the highest current you expect.

### Switch on
1. Connect the device: plus to plus, minus to minus.
2. Press **Output on**. [[Ctrl+O]] switches off at any time.
  => The box under the button says **CV**: the unit holds the voltage.
  !! CC | The device takes the whole limit. Check the wiring, then raise the limit if the device needs it.
3. Watch the current for a few seconds. A device that starts draws a peak first and settles after it.

![tf-on](The output is on: **CV**, 3.3 V and the current of the device.){w=110 pdf}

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

### If your screen does not match
| You see | Why | Do this |
|---|---|---|
| **Output off** right after connecting | The demo starts with its output on | Press it, then set the values |
| **CC** and a lower voltage | The limit is under what the device takes | Set the limit to 200 mA |
| **Set** shows another value | The window was closed without **Set** | Press **Set** over the voltage again |
| The plot stands still | It is paused | Press [[Space]] |

### What you did
- Set a current limit before the voltage
- Switched on and read the current
- Copied the statistics

Next, <<t-sleep::measure sleep current>>.

@@ t-sleep | Measure sleep current | Sleep current | tutorial
> You'll measure what a device draws while it sleeps, separate that from its pulses, and turn both into a battery life. About ten minutes, also with the demo.

| You need | You will learn |
|---|---|
| A running measurement, or the demo | To zero the current |
| A device that sleeps and wakes | To split sleep from pulses |
|  | To get a battery life |

### Prepare
1. Start from a running measurement, as at the end of <<t-first>>.
2. Turn the output off. Take the device off the posts if you can.
3. Press **Zero** beside the big figures, or [[Z]].
  => *"All ranges zeroed."* The status bar shows the zero is set.
  !! The button is grey | There is a fault, or a zero is running. Hover over it. It says why.
4. Connect the device and turn the output on.

![ts-zero](**Zero** beside the big figures.){w=26 pdf}

!note Why zero. | In the Low range a leftover of some nanoamperes is part of the reading. Zero takes it off. Zero again when the room or the unit has warmed up.

### Look at sleep alone
![ts-sleep](**Sleep** under the current: 4.2 µA with the demo.){w=52 pdf}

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

![right-pulses](One card for each kind of pulse, and one for the sleep.){w=56}

So for this device a shorter pulse helps far more than a lower sleep current.

### Turn it into battery life
1. Open **Battery** at the right.
2. Type the **Capacity** of the cell, 220 mAh for a CR2032.
  => **Battery life** shows the days with the load as it is.
3. Under **Change**, make **Pulse 1 every** longer.
  => The time after **Change** shows what the longer interval buys.

![battcard](Battery life from the measured pulses. Change shows a plan next to it.){w=46}

### If your screen does not match
| You see | Why | Do this |
|---|---|---|
| **Zero** is grey | A fault, or a zero is running | Hover over it. It says why |
| No **Sleep** figure | No pulses in the window | Choose **20 s** |
| Sleep near 0 or below | The zero is old | Take the device off and zero again |
| **Battery life** is empty | No capacity typed | Type the capacity |

### What you did
- Zeroed with the device off
- Read the sleep current and the share of each pulse
- Turned it into a battery life

To keep the evidence, <<t-record::record and export>>.

@@ t-record | Record and export | Record | tutorial
> You'll record every sample for ten seconds, measure one part and export it. About ten minutes, also with the demo.

| You need | You will learn |
|---|---|
| A running measurement, or the demo | To record every sample |
|  | To measure a part with cursors |
|  | To export |

### Record
1. At the top right, set the first box to **Timed** and type `10 s`.
2. Leave the rate at **400 kSPS**.
  => The hint on it says that every sample is saved.
3. Press **Record**, or [[F5]].
  => The button counts the time. The recording opens in its own tab when it is done.

![tr-rec](Timed, 10 s, every sample.){w=66 pdf}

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

![tr-cursors](Cursors A and B on two pulses, with the figures between them above the plot.){w=140 pdf}

!tip Exact edges. | [[S]] turns on **Snap**. Cursors and edges then jump to the nearest step of the current.

### Export
1. Press **Export** at the top right, or [[Ctrl+E]].
2. Choose **CSV, averaged** for a spreadsheet, or **Raw samples, .pacap** to keep everything.
3. For CSV, choose **Shown**, **Whole record** or **A to B**, and which columns to write.
4. Press **Export**.
  => The file is saved. The dialog told you its size before.

A `.pacap` file opens again here with everything in it, also on another computer.

![export](Export. The size is next to each format.){w=88}

### If your screen does not match
| You see | Why | Do this |
|---|---|---|
| **Record** is grey | No unit is connected | {Instrument > Connect...} |
| The tab does not open | The time is not over | Wait for the button to stop counting |
| A click sets no cursor | Cursors are off | Press the button with the two lines |
| *"Lost"* above 0 | The computer or network was busy | Close other programs and record again |

### What you did
- Recorded ten seconds of every sample
- Measured a part and saved it as a selection
- Exported the record


@@ t-trigger | Catch an event | Trigger | tutorial
> You'll let the unit wait for a pulse and catch each one with what happened before it. About five minutes, also with the demo.

| You need | You will learn |
|---|---|
| A running measurement, or the demo | To wait for a pulse |
|  | To catch many and compare them |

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

![trigdock](The Trigger tab: the condition, the capture and the trigger terminal.)

![tt-shot](One capture: the pulse starts at the trigger point, with 8 ms before it.){w=140 pdf}


### Catch many
1. Set **Mode** to **Normal** and press **Arm** again.
2. Open **Captures** at the bottom and let it run for a while.
  => One row for each catch, with peak, charge and lowest voltage. The plot beside it lays them over each other.
3. Press **Arm** once more to stop.

![captures](Captures of the demo pulse, one over the other.)

### If your screen does not match
| You see | Why | Do this |
|---|---|---|
| Nothing is caught | The level is over the pulses | Lower **Level** |
| A capture at once, without a pulse | **Mode** is **Auto** | Choose **Single** or **Normal** |
| The pulse sits at the edge | **Before trigger** is 0 % | Set 20 % |

### What you did
- Set an edge trigger on the current
- Caught one pulse, then many

To act on a bad one, see <<do-automate#Raise an alarm when a limit is passed>>.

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
| ^^MID^^ | 20 mA, set 20 to 50 mA | A processor at work |
| ^^HIGH^^ | 3 A | Radio, motors, charging |

With **Auto** on, you do not have to think about it. A fixed range is useful when you want no range changes at all in a record, for example to compare noise. A reading over the end of a fixed range is marked, not guessed.

!note The change itself. | For some microseconds at a range change nothing can be measured. The app joins the line across that gap. **View**, **Tracks**, **Not measured** marks it.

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
| ^^Sample^^ | One value of the converter. The app takes current samples in pairs | 800,000 a second for current, 200,000 for voltage |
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

![tour-n](The window with its seven areas numbered as in the table.)

### The seven areas
| Area | What it is for | More |
|---|---|---|
| **1 Menu bar** | Every command, the layout and the notices | <<menus>> |
| **2 Instrument bar** | Output, set values, readings, range, record | <<bar>> |
| **3 Left pane** | The settings of the output, and statistics | <<left>> |
| **4 Plot** | Live signal and recordings, one tab each | <<plot>> |
| **5 Right pane** | Results: pulses, battery, totals, selections | <<right>> |
| **6 Bottom panel** | Analysis, trigger, logic lines and logs | <<analyze>> |
| **7 Status bar** | Link, rates, losses, faults | <<status>> |

### Make it yours
- Drag the edge of a pane to resize it. Double-click puts it back.
- The arrow on a pane sends it to the edge. Press its name and it slides out over the plot.
- The square with an arrow gives a pane its own window, for a second screen.
- The list beside **Layout** at the top right has ready arrangements for the bench, sleep current, battery and logic.

All of it is in <<layout>>.

### Three ways to every command
The menus show everything. [[Ctrl+K]] opens the command palette: type a few letters of what you want. Keys are fastest, and [[?]] lists them.
