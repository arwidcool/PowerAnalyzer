@@ unit | Connectors and lights | Connectors | reference
> What is on the unit and what each part is for.

### Connectors
{tight}
| Connector | For |
|---|---|
| **USB-C** | Power. A charger with 21 or 20 V at 3 A |
| **DC input** | Power, 24 V |
| **Output posts** | Plus and minus of the device |
| **Sense** | Two wires that measure the voltage at the device |
| **Network** | RJ45, 10 or 100 Mbit |
| **USB-B** | Data to a computer |
| **Trigger** | SMA. Takes a pulse in or sends one, 3.3 V |
| **Logic port** | Eight lines D0 to D7, in or out, ground, and VCC_EXT for the supply of your logic |
| **Card** | microSD, FAT32, inside the unit. It holds the web app and the fonts |

!caution One source only. | Do not connect another supply to the output posts while the output is on. The unit gives current. It cannot take any.

### The POWER light
{tight}
| Light | Means |
|---|---|
| Off | No supply |
| Green, slow pulse | Off, ready to switch on |
| Blue, pulse | Starting |
| Green | On |
| Amber | Only 5 V from USB |
| Amber, pulse | The charger gave no 20 V |
| Red | The supply is too low or too high |

### Switch it on and off
Press POWER to switch on. Press it again to switch off: the output goes off first, the settings are saved, then the unit switches off, about 3 s later.

### The card
The card holds the page you open in the browser. Leave it in. Without it the unit measures as always, also from the desktop app, Python and SCPI, but serves no page.

@@ panel | The display and keys | Display | reference
> The unit works without a computer. The display has five main pages and five setup pages.

![panel-home](The home page: voltage, current, power and energy, with set values and range.){w=96}

The pictures of the display in this chapter come from the display's own program with example values.

### Keys and knob
| Key | Does |
|---|---|
| **Bottom keys** | The page written above each |
| **Right keys** | What is written beside each |
| **Knob** | Turn: move the frame, or change a value. Push: open or take. Long push: back |
| **Digits and dot** | Type a value |
| **ENTER** | Take it |
| **DEL** | Delete the last digit |
| **OUTPUT** | Output on and off |
| **POWER** | The unit on and off |

The frame goes away after 5 s. Turn or push the knob to see it again.

Hold the knob for 1.5 s and the output goes off, on any page.

### Set a value
1. On the home page press **SET V** or **SET I**.
2. Type the value and press ENTER. Or turn the knob and push it.
  => *"Set. Press OUTPUT to start"* when the output is off.
  !! *"Highest is 15.2 V"* | The value is over a ceiling.

With the knob, each push goes one digit finer.

### Home
| Item | Shows |
|---|---|
| **Top line** | Output, CV or CC, temperature, supply |
| **VOLTAGE** | Measured, and **SET** |
| **CURRENT** | Measured, and **LIMIT** |
| **POWER** | Now |
| **ENERGY** | Since the last reset, with its time |
| **ZERO** | Zeroes the current. Asks **Quick** or **Full** with the output off |
| **REC** | A recording runs in the app |
| **BATT** | A simulated battery runs |

### GRAPH
![panel-graph](The graph with all three traces.){w=96}

| Key | Does |
|---|---|
| **TRACE** | All, or one of current, voltage and power |
| **SCALE** | Linear, or decades |
| **CURSOR** | A, B or off. Between them it shows time, peak and charge |
| **Live** | Push the knob on it to pause and go on |
| **Time** | Push on the graph and turn: 200 ms, 2 s, 20 s, 10 min |

### STATS
![panel-stats](Statistics between two cursors.){w=96}

**SHOW** chooses current, voltage or power. **TIME** chooses the time, the whole run or **A to B**. **RESET** starts again.

### LOG
Events with their time. **FILTER** shows all or only faults. **CLEAR** empties it. **TOP** goes to the newest.

### SETUP
| Page | Has |
|---|---|
| **OUTPUT** | Voltage, limit, relays, discharge, battery |
| **SEQ** | A short sequence of holds and ramps, with **RUN** and **ADD STEP** |
| **LIMITS** | Trips, ceilings and the last fault. **CLEAR FAULT** is here |
| **I/O** | The logic lines and a trigger on one of them |
| **SYSTEM** | Measurement, display, front panel, network, system |

![panel-output](Setup, page OUTPUT.){w=96}

The rows have the same names as in the app, so <<settings>> explains them. Only the display has these:
| Row | Does |
|---|---|
| **Theme** | **Lab**, **Focused** with large figures, or **Safe** |
| **Key lights** | How bright the keys are |
| **Key theme** | Their colours |
| **Sound** | How loud |
| **Startup intro** | The clip at the start |
| **Fan** | Auto or fixed |

### Messages on the display
| It says | Do this |
|---|---|
| *"Turn the output off first"* | Press OUTPUT |
| *"Clear the fault first"* | Read it, then press CLEAR |
| *"Stop the sequence first"* | STOP on the page SEQ |
| *"Busy, try again"* | Another program changed something. Try once more |
| *"Weak charger. Use 20 V 3 A."* | Use another charger |
| *"Disturbed. Restart the unit."* | Off with POWER, wait 5 s, on |
| *"Set the trigger port to Out"* | On the page Front panel |
| *"No SD card"* | Put the card in, open the battery page again |
| *"No batteries on the card"* | Update the web app |
| *"Battery file is damaged"* | Update the web app |

@@ specs | Specifications | Specifications | reference
> What the unit does, from its settings and its design. Figures marked measured come from tests on one unit and are not a promise for every unit.

### Output
| | |
|---|---|
| **Voltage** | 0 to 15 V, in steps of 238 µV |
| **Current** | up to 3 A, limit in steps of 839 µA |
| **Direction** | Source only |
| **Modes** | Constant voltage, constant current, sequence, simulated battery |
| **Own capacitor** | 44 µF |
| **At low voltage** | The current is limited so that the output stage takes 5 W at most |

### Measurement
| | |
|---|---|
| **Current ranges** | 400 µA, 40 mA, 3 A |
| **Range ends** | Low 200 to 450 µA, Mid 20 to 50 mA |
| **Current samples** | 400,000 a second, each the mean of two |
| **Voltage samples** | 200,000 a second |
| **Converter** | 16 bit |
| **Remote sense** | Two wires |

### Measured on one unit
| What | Conditions | Result |
|---|---|---|
| Noise of the current, Low | 5 V, all samples, rms | 0.7 µA |
| Noise of the current, Mid | 5 V, all samples, rms | 33 µA |
| Noise of the current, High | 5 V, all samples, rms | 2.5 mA |
| Set voltage | 1 to 4 V, settled, nothing connected, by the unit's own meter | within 0.3 mV |

Noise falls with the mean: over 100 ms, 40,000 samples go into one reading.

### Protection
| | |
|---|---|
| **Over-voltage trip** | 0.1 to 16 V |
| **Over-current trip** | 1 mA to 3.3 A, delay 0 to 1 s |
| **Short guard** | On, Off |
| **Supply** | Output off under 17 V |
| **Start** | The output is always off |

### Trigger, sequence and logic
| | |
|---|---|
| **Trigger pulse** | Delay 0 to 100 ms, width 3 µs to 100 ms |
| **Sequence** | 256 steps, from 250 µs, 10,000 repeats |
| **Sine and square** | Period from 1 ms |
| **Trigger in** | 3.3 or 5 V |
| **Trigger out** | 3.3 V, less into 50 Ω |
| **Logic lines** | 8, in or out, 3.3 to 5.5 V on VCC_EXT |

### Connections
| | |
|---|---|
| **Supply** | USB-C 21 or 20 V at 3 A, or 24 V |
| **Network** | 100 Mbit Ethernet, DHCP or fixed address |
| **Protocols** | HTTP, SCPI, HiSLIP, raw samples |
| **Display** | 480 x 320, 22 keys, POWER, knob |

### What the app needs
A current version of Chrome, Edge, Firefox or Safari. A large screen for the full window, or a phone.
