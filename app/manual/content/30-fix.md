@@ trouble | Fix it by what you see | By symptom | howto
> Find what you see, then do what is beside it, from the top. The exact words of the app are in <<messages>>.

### No connection
| You see | Why | Do this |
|---|---|---|
| **Link None** in the status bar | No unit was chosen | {Instrument > Connect...} |
| *"No answer from the unit. Check power and network."* | The unit is off, or not on this network | Is the POWER light green? Is the cable in? On the unit, **Network** must show **100 Mbit, full** |
| *"The unit is open in another page."* | One page or program reads the samples at a time | Close the other page, then **Try again** |
| *"The unit answers but sends no samples."* | Another program holds the stream, or it hangs | Close the other program. Then restart the unit |
| **Reconnecting** that never ends | The address changed | Read the address on the unit and connect to it. A fixed address stays |
| The page is blank or old | The browser kept a part | Reload with [[Ctrl+Shift+R]] |

### The output does not go on
| You see | Why | Do this |
|---|---|---|
| **Output on** is grey | A fault, or nothing connected | Hover over it. It says why |
| A red bar over the plot | A protection switched off | Read it, fix the cause, press **Clear fault** |
| *"Output stays off"* | The unit or its sequence is set above the limits of the device | **Use safe values**, or change the device |
| *"Output relay is held open. Set it to Auto."* | The relay was set to **Open** | Press **Auto** in **Output** |
| It goes on and off at once | A trip | <<faults>> |
| The unit says the charger is weak | No 20 V at 3 A | Use another charger or the DC input |

### The voltage is wrong
| You see | Why | Do this |
|---|---|---|
| Lower than set, **CC** lit | The device takes the whole limit | Raise the limit or find the short |
| Lower than set, **CV** lit, at the device only | Drop in the leads | <<do-output#Correct for the drop in the leads>> |
| Falls at high current and very low voltage | **LDO power limit** holds the heat in the output stage | Lower the current, or raise the voltage |
| Stays up after switching off | A capacitor in the device | **Discharge now** |

### The current looks wrong
| You see | Why | Do this |
|---|---|---|
| Some nanoamperes with nothing connected | The zero moved | <<do-measure#Zero the current>> |
| A slow drift after a change of voltage | The unit's capacitor settles | Wait. **Settling** shows the first 5 s |
| A short spike where the voltage changes | What is left of the capacitor's current | Measure beside it |
| Gaps in the trace | Something was not measured there | Point at the gap. It says what |
| **Over range** | A fixed range is too small | **Auto** |
| **Readings Uncorrected** | The calibration was not loaded | Restart the unit. If it stays, calibrate |
| *"Disturbed. Restart the unit."* | The unit's own supply is not steady, and the Low range reads wrong | Switch it off with POWER, wait 30 s, switch on |

### The plot is hard to read
| You see | Why | Do this |
|---|---|---|
| A flat line with needles | Small and large currents together | **Log I** |
| Peaks cut off with a number on top | **Labels** or **Windows** is chosen for peaks | <<plot#Peaks above the scale>> |
| Nothing moves | Paused | [[Space]] |
| The trace has steps when zoomed in | Those are the samples | This is the finest there is |
| Slow drawing | A long window at the full rate | Lower **Rate** over the plot. Recordings keep every sample |

### Recording and files
| You see | Why | Do this |
|---|---|---|
| **Lost** is not 0 | The network could not keep up | Use a cable instead of Wi-Fi. Stop other transfers |
| The file is missing | The browser refused the download | Allow downloads for this address |
| *"Not a PowerAnalyzer recording."* | Another kind of file, or cut at the start | Take the original |
| The app closed while recording | A crash or a power cut | At the next start, **Reopen your work?** offers what was saved |

@@ faults | Every fault | Faults | lookup
> A fault is something the unit noticed about itself or the output. A red bar over the plot shows a new one. **Faults** at the bottom lists them with their time.

### Clear a fault
1. Read what it says and remove the cause.
2. Press **Clear fault** in the red bar, on the unit press CLEAR.
  => *"Fault cleared. Output stays off."*
  !! Fault still there | The cause is still there.
3. Turn the output on again.

**Show the moment** jumps to the place in the plot where it happened, as long as the samples are still held.

### Faults that switch the output off
%gen faults-off

### Faults that leave the output on
%gen faults-on

A number under 32 is a step of the start checks that failed.

@@ messages | Every message | Messages | lookup
> What the app says at the bottom of the window, and what to do. **Notices** at the top right keeps them.

### Connecting and controlling
%gen msg-link

### Zero, ranges and output
%gen msg-output

### Recording and files
%gen msg-files

### Sequences and batteries
%gen msg-seq

### Formulas
%gen msg-math

### Updates
%gen msg-update
