@@ look | The unit at a glance | At a glance | reference
%full
> Every key, light and connector on the case, with its number. The home page of the display is shown with example values.

### Front
![hw-front-full](Front of the full instrument.){w=122}

{co}
| No. | Part | What it does |
|---|---|---|
| 1 | **Display** | 3.5 inch, 480 x 320 |
| 2 | **Bottom keys** | Open the page written above each: HOME, GRAPH, STATS, LOG, SETUP |
| 3 | **Side keys** | Do what is written beside each |
| 4 | **Digits, dot, DEL** | Type a value. **DEL** takes the last digit away |
| 5 | **ENTER** | Takes the typed value |
| 6 | **Knob** | Turn: move or change. Push: open or take. Long push: back |
| 7 | **OUTPUT** | Output on and off |
| 8 | **POWER** | Unit on and off. Its light shows the state of the supply |
| 9 | **Trigger** | A pulse in or out |
| 10 | **Logic port** | Eight lines, in or out, ground and VCC_EXT |
| 11 | **Sense** | Two wires that measure the voltage at the device |
| 12 | **Black post** | Output minus, 4 mm |
| 13 | **Red post** | Output plus, 4 mm |

### Left side
![hw-side-full](Left side of the full instrument, front to the right.){w=138}

{co}
| No. | Part | What it does |
|---|---|---|
| 1 | **Ethernet** | RJ45, 10 or 100 Mbit |
| 2 | **USB-B** | USB 3.0 data to a computer |
| 3 | **USB-C** | Power in. No data |
| 4 | **Lower vents** | Air in. The same on the right |
| 5 | **Upper vents** | Air out. The same on the right |

### Back
![hw-back-full](Back of the full instrument.){w=108}

{co}
| No. | Part | What it does |
|---|---|---|
| 1 | **Vents** | Air |
| 2 | **Mains switch** | Red rocker. Switches the mains module |
| 3 | **Fuse drawer** | Fuse of the mains input |
| 4 | **Mains socket** | IEC C14, for a mains cable with a C13 plug |
| 5 | **Upper screws** | M3, two. They hold the top cover |
%end
%solo
> Every connector on the case, with its number. The unit has no keys and no display: you use it from a browser.

![case-standalone](Render of the standalone.){w=120}

### Front
![hw-front-solo](Front of the standalone.){w=156}

{co}
| No. | Part | What it does |
|---|---|---|
| 1 | **Trigger** | A pulse in or out |
| 2 | **Logic port** | Eight lines, in or out, ground and VCC_EXT |
| 3 | **Sense** | Two wires that measure the voltage at the device |
| 4 | **Black post** | Output minus, 4 mm |
| 5 | **Red post** | Output plus, 4 mm |
| 6 | **Power light** | Lit while the unit has power |

### Left side
![hw-side-solo](Left side of the standalone, front to the right.){w=156}

{co}
| No. | Part | What it does |
|---|---|---|
| 1 | **Ethernet** | RJ45, 10 or 100 Mbit |
| 2 | **USB-B** | USB 3.0 data to a computer |
| 3 | **USB-C** | Power in. No data |

The back, the right side and the bottom have no connectors.
%end

@@ need | What you need | What you need | howto
> Check that everything is there and undamaged before you connect power.

%full
![hw-need-full](The unit and what you need beside it.){w=140}
%end
%solo
![hw-need-solo](The unit and what you need beside it.){w=150}
%end

### Beside the unit
{tight}
| Thing | What it must be |
|---|---|
%full
| **Mains cable** | With an IEC C13 plug, for the sockets in your country |
| **Or a USB-C charger** | USB-C PD with 20 V or 21 V at 3 A or more, and a cable for 3 A |
%end
%solo
| **USB-C charger** | USB-C PD with 20 V or 21 V at 3 A or more |
| **USB-C cable** | For 3 A or more |
%end
| **Data cable** | USB-A to USB-B 3.0, or an Ethernet cable. A USB 2.0 cable works too |
| **Two leads** | For 4 mm posts, thick enough for your current, see <<device#Drop in the leads>> |
| **Thin wire** | 26 to 20 AWG, 0.13 to 0.5 mm², for sense and trigger |
| **Computer or phone** | With a current browser[[full:. Not needed for work at the front panel]] |

### Look it over
1. Look for cracks, loose screws and bent pins on the logic port.
2. Turn the unit and listen. Nothing may rattle.
%full
3. Turn and push the knob, and press every key. Each one moves freely and comes back.
%end

!caution Damaged? | Do not connect power. Open the case only as in <<care#Open the case>>.

@@ install | Set up and first power-on | Set up | howto
> Place the unit, choose a supply, switch on and see that it is ready. About ten minutes.

### Place it
%full
- Stand it upright on its feet on a hard, dry surface, indoors.
- Keep the vents on both sides and at the back free. Air goes in low and out high.
- Nothing on top that hangs over the upper vents.
%end
%solo
- Lay it flat on a hard, dry surface, indoors, with nothing on top.
- Leave air around it. The case is closed and gives its heat off through its surface.
%end
- Leave room at the left side for the cables.
- Do not put it on cloth or beside a heater.

### Choose a supply
| Supply | What it must give | Good for |
|---|---|---|
%full
| **Mains** | The voltage the module inside is made for | The bench. The module gives 24 V DC to the main board |
%end
| **USB-C PD** | 20 V or 21 V at 3 A or more | One cable, any desk |
| **USB-C with 5 V only** | Not enough | The unit starts and says so. The output stays off |

%full
Use one of the two at a time. With both, the unit takes the one with the higher voltage.

%end
Read the label of the charger. It must have a line with **20 V** and **3 A** or more, so 60 W at least. A 45 W charger gives 2.25 A at 20 V and does not start the output. Lower voltages are not used.

!note Hum from a charger. | A USB-C charger can add 100 Hz hum of up to 1.6 µA peak to the Low range.

%full
### Switch on from the mains
1. Leave the output posts empty. No charger in the USB-C socket.
2. Check that the module in your unit is made for your mains voltage.
3. Set the red switch at the back to off.
4. Plug the mains cable into the unit, then into the wall socket.
5. Switch the red switch on.
  => The **POWER** light pulses green slowly: ready.
  !! The light stays dark | See <<trouble#No power>>.
  !! The light is red | The supply inside is under 17 V or over 26 V. Switch off and have it checked.
6. Press **POWER**.
  => The light stays green. The display shows its start picture, then the home page with the output off.
7. Read the top line of the display. It shows the voltage of the supply, about 24 V.

### Switch on from USB-C
![hw-usbc-full](The charger goes to the USB-C socket at the left side.){w=104}

1. Leave the output posts empty. Mains cable out.
2. Connect the charger to the USB-C socket at the left side.
  => The **POWER** light pulses green slowly: ready.
3. Press **POWER**.
  => The light stays green, and the home page comes up.
  !! The light pulses amber | The charger gave no 20 V. Use one with 20 V at 3 A.

### Switch off
1. Press **POWER**. The output goes off first, the settings are saved, and the unit is off after about 3 s.
2. Switch the red switch at the back off, or pull the charger.

With the red switch on or a charger connected, the front panel stays awake and the light pulses.
%end
%solo
### Switch on
![hw-usbc-solo](The charger goes to the USB-C socket at the left side.){w=104}

The standalone has no POWER key. It is on while it has power.

1. Leave the output posts empty.
2. Connect the Ethernet cable, or a USB cable to your computer.
3. Connect the USB-C charger.
  => The power light is lit. The unit starts with the output off.
4. Open the page of the unit in a browser, see <<host>>.
  => The app opens. **Input** under **Hardware** says USB-C and shows about 20 V.
  !! *"USB-C power refused"* | The charger has no 20 V at 3 A. Use another one.

To switch off, turn the output off in the app, wait a few seconds so that the settings are saved, then pull the USB-C plug.
%end

### Start checks
At every start the unit checks its supplies, converters, memory and links. Then it zeroes the three current ranges, which takes about a minute in the background. The output is always off after a start.

| Result | You see |
|---|---|
| All right | [[full:The home page, and no fault]][[solo:No fault]] in the app. **Start checks** on the page **System** of the settings lists what was checked |
| A check failed | A fault with a number under 32. Restart once. If it stays, see <<trouble>> |

### Before the first measurement
1. Let the unit warm up for 20 minutes if you measure under a few microamperes.
2. With nothing at the posts and the output off, press [[full:**ZERO** on the home page for 2 s, or ]]**Zero current** in the app.
3. Connect your device as in <<device>>.
