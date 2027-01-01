%full
@@ controls | Keys, knob and lights | Front panel | reference
> The front panel works without a computer. This chapter covers its hardware. What each page of the display shows is in the user manual.
%gen manuals

### Keys
| Key | Press | Hold |
|---|---|---|
| **Bottom keys**, 5 | Open HOME, GRAPH, STATS, LOG or SETUP, or what is written above them | |
| **Side keys**, 3 | Do what is written beside them | On the home page **ZERO**, 2 s: full zero |
| **0 to 9**, **dot** | Type a value | |
| **DEL** | Takes the last digit away | |
| **ENTER** | Takes the value | |
| **OUTPUT** | Output on, output off | |
| **POWER** | Unit on, unit off | |

### Knob
| Do | Effect |
|---|---|
| Turn | Moves the orange frame, or changes the value in it. 30 steps a turn |
| Push | Opens or takes. While you set a value, each push goes one digit finer |
| Long push | Back |
| Hold for 1.5 s | Output off, from any page |

The frame goes away after 5 s. Turn or push the knob to see it again.

### Set voltage and limit
1. On the home page press the side key beside **SET V**.
2. Type the value and press **ENTER**, or turn the knob and push it.
3. Do the same with **SET I** for the current limit.
4. Press **OUTPUT**.
  => The top line says **OUTPUT ON** and **CV**.
  !! *"Highest is 15.2 V"* | The value is over a ceiling. Type a lower one.

### POWER light
{tight}
| Light | Means | Do this |
|---|---|---|
| Off | No supply | Check the cable and the switch at the back |
| Green, slow pulse | Off, ready | Press **POWER** |
| Green | On, or starting | |
| Amber, pulse | On, and the charger gave no 20 V | Use a charger with 20 V at 3 A |
| Blue, pulse | The main board does not answer | Take the power away for 10 s and start again |
| Purple | Firmware is being written. The keys do nothing | Wait, and leave the power on |
| Red | Supply under 17 V or over 26 V | Check the supply |

### Key lights
There is a light under every key. The keys glow, and a key lights up while it is pressed. Under SETUP, SYSTEM you set **Keys pressed** and **Keys at rest**, how bright a key is while pressed and otherwise, and **Key theme**, the colours. All key lights are off while the unit is off.

### Sound
A buzzer plays a short tune with the start picture. **Sound** sets how loud, down to silent. **Startup intro** switches picture and tune off. Both are under SETUP, SYSTEM.

You also hear one or two clicks when the output switches. They come from the relays and are normal.

### Display
3.5 inch, 480 x 320. **Brightness** starts at 60 %. **Theme** offers **Lab**, **Focused** with large figures, and **Safe**.
%end
%solo
@@ controls | Control from a computer | Control | howto
> The standalone has a power light and nothing to press. The app does the rest.
%gen manuals

### The power light
| Light | Means |
|---|---|
| Lit | The unit has power |
| Dark | No power. Check the charger and its cable |

The light says nothing about the output. The app shows the state of the output, the supply and every fault.

### Set voltage and limit
1. Open the app, see <<host>>.
2. Press **Limit** over the current, type a value and press **Set**.
3. Press **Set** over the voltage, type a value and press **Set**.
4. Press **Output on**.
  => The button turns orange and says **Output off**. The box under it says **CV**.

### Where to find what
| To | In the app |
|---|---|
| Switch the output | **Output on**, **Output off**, or [[Ctrl+O]] |
| See the supply | **Hardware**, **Input** |
| See a fault | The red bar over the plot, and **Faults** |
| Clear a fault | **Clear fault** in the red bar |
| Set trips and ceilings | {Instrument > Settings...}, page **Protection** |
| Zero the current | **Zero current** |
| Restart the unit | {Instrument > Settings...}, page **System**, **Restart unit** |

### Without the app
SCPI on port 5025 and the Python package do the same from a program. When no page opens in the browser, both still work.

### Relays you can hear
One or two clicks when the output switches come from the relays and are normal.
%end

@@ area | Operating limits | Limits | reference
> How far voltage and current go, and what the output cannot do.

### Operating area
3 A at 0 to 15 V set range.

![hw-area](Operating area. The circles are measured with a limit of 3 A and a 24 V DC supply.){w=150}

| Limit | Value | Conditions |
|---|---|---|
| Voltage | 0 to 15 V | Up to 15.2 V can be set, as room for the drop in the leads |
| Current | 3 A | 24 V DC supply |
| Current, short peaks | 5 A | For about 25 µs, into an empty capacitor |
| Lowest real voltage | About 70 mV | Set to 0 V, output on |

### Heat at low voltage
Below about 4.5 V the heat in the output stage is held at 5 W. This is heat inside the unit, not output power. It lowers the current only at very low voltages: about 1.8 A at 2 V, 1.3 A at 1 V.

| Output voltage | Current you can draw |
|---|---|
| 0.93 V | 1.30 A |
| 1.5 V | 1.52 A |
| 2.13 V | 1.88 A |
| 3.55 V and up | 3.00 A |

The supply in front of the output stage follows the output, but does not go under 4.8 V. At a low output voltage the difference stays in the output stage as heat. When the heat would pass 5 W, the unit lowers the current limit. A lower heat can be set with **LDO power limit**, 1 to 5 W.

### What the supply allows
| Supply | Allows |
|---|---|
%full
| **Mains** | 24 V DC, up to 4 A, for the main board |
%end
| **USB-C, 20 V or 21 V at 3 A** | The set range of 0 to 15 V |
| **USB-C under 20 V, or under 3 A** | No output |

The figures at 3 A in this manual are for a 24 V DC supply.

### What the output cannot do
- It sources only. It is no electronic load and cannot take current.
- A capacitor in your device keeps its charge until the device uses it or you discharge it.
- When a load is switched on hard, the current can pass the limit for up to about a millisecond.
- A change of range can move the output by some millivolts, about 17 mV for less than 0.5 ms with 10 mA pulses.

@@ output | How the output behaves | Output | explanation
> What happens when you switch on, when the load changes, at the current limit and when you switch off.

### Switching on
1. The unit checks that no fault is active and that nothing holds the posts up.
2. The output relay closes at 0 V.
3. The voltage rises to the set value.
4. About a second later, at higher voltages up to about 4 s later, the unit trims the voltage once.

| Figure, nothing connected | Typical |
|---|---|
| Rise to 5 V, 10 to 90 % | 8 ms |
| Rise to 12 V, 10 to 90 % | 15 ms |
| Over the set value | 1 to 8 mV |

With **Charge first** on, the unit charges its own capacitor before the relay closes. The first current peak is then your device's alone, but the device gets the full voltage at once.

### Constant voltage and constant current
| State | The unit holds | You see |
|---|---|---|
| **CV** | The voltage. The device takes what it needs | **CV** |
| **CC** | The current limit. The voltage falls as far as the device needs | **CC** |

The unit changes between the two by itself.

### At the current limit
![hw-limit](Voltage and current after an overload, for the three settings of At the limit.){w=172}

| Setting | What it does | Good for |
|---|---|---|
| **Hold current** | Holds the limit. In use at first | Slow starts, large capacitors |
| **Fold back** | Under about 1 V it lowers the current to 100 mA and tries again each second | Wiring that may short |
| **Turn off** | Output off after a time you set, 1 ms to 10 s, at first 100 ms | Devices that must not run half powered |

In a short circuit with **Hold current**, limits up to 1 A are held. Limits of 2 A and 3 A come down to about 1 A, because of the heat in the output stage.

**Short guard** switches off when the current stays over the limit. With it on, a load over the limit by more than 15 mA for 5 ms ends in the fault *"Over-current"*.

### Capacitors in the device
A capacitor at your device is charged with the current limit. Time = capacitance x voltage / current.

**Example.** 1000 µF to 9.2 V with a limit of 2 A takes 67 ms, and the voltage goes at most 7 mV over.

- Choose **Hold current**.
- If a trip ends the start, raise the limit or turn **Short guard** off.
- A capacitor still charged from before can stop the start with the fault *"Over-voltage"*. Discharge it first.

### When the load changes
| Step | Voltage dips by |
|---|---|
| 0.3 A at 3.3 V | 10 mV |
| 1 A at 5 V | 16 mV |
| 1 A at 12 V | 35 mV |

Typical, at the unit. Long leads add their own dip.

### Switching off
The voltage goes to 0 V and the relay opens. With the output off, the plus post is not connected to the regulator.

### Discharge
A second relay puts 94 Ω across the posts and empties the capacitors of your device.
| Setting | Does |
|---|---|
| **Discharge now** | One discharge, with the output off |
| **Auto discharge** | One at every switch-off |
| **Discharge time** | 1 to 10 s. It ends earlier once the voltage is under 0.5 V |

For a capacitance C at the device the voltage falls to a third in about 94 Ω x C. 1000 µF takes about 0.1 s.

!warning No battery. | Never discharge with a battery at the posts.

### Relay
| Setting | Relay |
|---|---|
| **Auto** | Follows the output |
| **Closed** | Needs the output on. Back to **Auto** when the output goes off |
| **Open** | Stays open. The output cannot be used |

@@ measuring | How the unit measures | Measuring | explanation
> Three ranges, one reading. What to know to trust it.

### Ranges
| Range | Shunt | Up to | Can be set | Smallest step | Loss at the end |
|---|---|---|---|---|---|
| **Low** | 200 Ω | 400 µA | 200 to 450 µA | 9.5 nA | 80 mV, 90 mV at 450 µA |
| **Mid** | 2 Ω | 20 mA | 20 to 50 mA | 954 nA | 40 mV, 100 mV at 50 mA |
| **High** | 20 mΩ | 3 A | | 95 µA | 60 mV |

The voltage is regulated after the shunts, so their loss does not reach your device.

### Auto and fixed ranges
| Choice | Use it |
|---|---|
| **Auto** | Nearly always. The unit goes to a coarser range in microseconds and comes back once the reading is steady |
| **Low**, **Mid**, **High** | To keep one range. Too much current shows **Over range**, and the unit protects itself by going to a coarser range |

### Zero
| Zero | When | Takes |
|---|---|---|
| By itself | At every start, then every 30 min while the output is off | About a minute, in the background |
| **Zero current**, output off | You press it | Seconds |
| **Zero current**, output on | What flows now counts as 0 until you undo it | At once |

### Settling
- At a change of range a few samples, less than 0.1 ms, are not measured.
- After a change of voltage the unit takes the current of its own 44 µF off the reading. For the lowest currents wait some seconds.
- After a large load has gone, Low is within 10 % after 0.1 to 1.7 ms. After a step down in voltage it can take some hundred milliseconds.
