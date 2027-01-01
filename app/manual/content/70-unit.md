@@ unit | Connectors and lights | Connectors | reference
> What is on the unit and what each part is for.

### Connectors
{tight}
| Connector | What it is | For |
|---|---|---|
| **Output posts** | Red plus and black minus, 4 mm | Your device |
| **Sense** | 2 poles, lever terminal | Two wires that measure the voltage at the device |
| **Logic port** | 2 x 5 pins, 2.54 mm | Eight lines D0 to D7, in or out, ground and VCC_EXT |
| **Trigger** | 2 poles, lever terminal | A pulse in or out |
| **Network** | RJ45, 10 or 100 Mbit | The app and programs |
| **USB-B** | USB 3.0, also USB 2.0 | Data to a computer |
| **USB-C** | Power only, no data | A USB-C PD charger |
| **DC input** | 2 poles, screw terminal inside the case. No barrel jack | 24 V |
| **Card** | microSD, FAT32, inside the unit | The web app and the fonts |

For the lever terminals, press the orange lever, push the wire in and let go. Wire of 26 to 20 AWG fits.

### Where they are
![ports-full](Render of the full instrument, with what is where on the front and left side.){w=170 pdf}

| Side of the case | From left or front | Connectors |
|---|---|---|
| **Front edge** | Left to right | Trigger, logic port, sense, black post, red post |
| **Left side** | Front to rear | Card (inside), network, USB-B, USB-C |
| **Inside** | Rear edge of the board | DC input, reached with the case open |

The rear of the full case has vents and the mains inlet, with a fuse drawer and a switch. The standalone has the same front and left side, and takes USB-C only.

![case-full-back](Render of the rear with the mains inlet, and the left side.){w=130 pdf}

### Logic port pins
Pin 1 is at the lower left, seen from the front. Odd pins are in the lower row.

| Pin | Signal | UART, I2C or SPI |
|---|---|---|
| 1 | D6 | UART TX |
| 2 | D7 | UART RX |
| 3 | D0 | SPI CS |
| 4 | D1 | SPI SCK |
| 5 | D2 | SPI MISO |
| 6 | D3 | SPI MOSI |
| 7 | D4 | I2C SDA |
| 8 | D5 | I2C SCL |
| 9 | GND | |
| 10 | VCC_EXT | 3.3 to 5.5 V from your board |

### Sense, trigger and DC input
| Terminal | Pin 1 | Pin 2 |
|---|---|---|
| **Sense** | SENSE- | SENSE+ |
| **Trigger** | Ground | Signal. In: 3.3 V logic. Out: 3.3 V through 220 Ω |
| **DC input** | Plus, through a fuse | Minus |

!caution One source only. | Do not connect another supply to the output posts. The unit gives current. It cannot take any.

### The POWER light
{tight}
| Light | Means |
|---|---|
| Off | No supply |
| Green, slow pulse | Off, ready to switch on |
| Green | On, or starting |
| Amber, pulse | The charger gave no 20 V |
| Blue, pulse | The main board does not answer |
| Purple | Firmware is being written. The keys do nothing |
| Red | The supply is too low or too high |

### Switch it on and off
Press POWER to switch on. Press it again to switch off: the output goes off first, the settings are saved, then the unit switches off, about 3 s later.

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

![panel-setv](Typing a voltage. The field has an orange frame until ENTER takes the value.){w=72}

### Home
| Item | Shows |
|---|---|
| **Top line** | Output, CV or CC, link, temperature, supply |
| **VOLTAGE** | Measured, **SET**, and **OVP**: the over-voltage trip. 0: not set |
| **CURRENT** | Measured, **LIMIT**, and **OCP**: the over-current trip. 0: not set |
| **POWER** | Now |
| **ENERGY** | Since the last reset, with its time |
| **ZERO** | Press: quick zero. Hold 2 s: full zero, with the output off |
| **REC** | A recording runs in the app |
| **BATT** | A simulated battery runs |

### GRAPH
![panel-graph](The graph with all three traces.){w=96}

| Key | Does |
|---|---|
| **TRACE** | All, or one of current, voltage and power |
| **SCALE** | Linear, or decades |
| **CURSOR** | A, B or off. Between them it shows time, peak and charge |
| **Now** | Push the knob on it for **Avg**. **Now** shows the newest reading, **Avg** the mean |
| **Live** | Push the knob on it to pause and go on |
| **Time** | Push on the graph and turn: 200 ms, 2 s, 20 s, 10 min |

### STATS
![panel-stats](Statistics between two cursors.){w=96}

**SHOW** chooses current, voltage or power. **TIME** chooses the time, the whole run or **A to B**. **RESET** starts again.

### LOG
![panel-log](The event log with a trip and its clearing.){w=72}

Events with their time. **FILTER** shows all or only faults. **CLEAR** empties it. **TOP** goes to the newest.

### SETUP
| Page | Has |
|---|---|
| **OUTPUT** | Voltage, limit, relays, discharge, battery |
| **SEQ** | A short sequence of holds and ramps, with **RUN** and **ADD STEP** |
| **LIMITS** | Trips, ceilings and the last fault. **CLEAR FAULT** is here |
| **I/O** | The logic lines and a trigger on one of them |
| **SYSTEM** | Measurement, display, front panel, network, system |

![panel-output](Setup, page OUTPUT. Turn the knob to move, push to open.){w=72}

#### SEQ
![panel-seq](Setup, page SEQ: the steps and their shape.){w=72}

**RUN** plays the steps, **ADD STEP** adds one.

#### LIMITS
![panel-limits](Setup, page LIMITS: the trips and ceilings.){w=72}

#### I/O
![panel-io](Setup, page I/O: the eight lines and a trigger on one of them.){w=72}

**ARM** waits for the edge on the chosen line. **LOGIC** turns the port on and off.

<div class="g2"><div>
#### SYSTEM
![panel-system](Setup, page SYSTEM.){w=72}
</div><div>
#### Battery running
![panel-batt](A simulated battery runs: STOP, PAUSE and Set charge.){w=72}
</div></div>

The rows have the same names as in the app, so <<settings>> explains them. Only the display has these:
| Row | Does |
|---|---|
| **Theme** | **Lab**, **Focused** with large figures, or **Safe** |
| **Keys pressed**, **Keys at rest** | How bright a key is while pressed, and otherwise. 0 % is dark |
| **Key theme** | Their colours |
| **Sound** | How loud |
| **Startup intro** | The clip at the start |
| **Fan** | Auto or fixed |

### Messages on the display
{tight}
| It says | Do this |
|---|---|
| *"Turn the output off first"* | Press OUTPUT |
| *"Clear the fault first"* | Read it, then press CLEAR |
| *"Stop the sequence first"* | STOP on the page SEQ |
| *"Busy, try again"* | Another program changed something. Try once more |
| *"Weak charger. Use 20 V 3 A."* | Use another charger |
| *"Disturbed. Restart the unit."* | Off with POWER, wait 30 s, on |
| *"Set the trigger port to Out"* | On the page Front panel |
| *"No SD card"* | Put the card in, open the battery page again |
| *"No batteries on the card"* | Update the web app |
| *"Battery file is damaged"* | Update the web app |

@@ specs | Specifications | Specifications | reference
> What the unit does, with the conditions of each figure. Figures are typical measurements, not guaranteed limits. Figures at 3 A are for a 24 V DC supply.

### Output
| Figure | Value | Conditions |
|---|---|---|
| **Voltage** | 0 to 15 V | Up to 15.2 V, room for the drop in the leads |
| **Voltage step** | 238 µV | |
| **Set voltage** | Within 1 mV | 0.1 to 15 V, nothing connected, settled |
| **Current** | Up to 3 A | 24 V DC supply |
| **Current, short peaks** | 5 A | For about 25 µs, into an empty capacitor |
| **Current limit step** | 839 µA | |
| **Current limit** | Within 0.5 mA of the set value | 10 mA to 2 A, 1.5 to 12 V |
| **Heat in the output stage** | 5 W at most, settable 1 to 5 W | Not output power. Matters below about 4.5 V, see <<power#How much current you get>> |
| **Direction** | Source only | |
| **Modes** | Constant voltage, constant current, sequence, simulated battery | |
| **Fall** | 9 to 3.3 V in about 52 ms | Nothing connected |
| **Output noise** | 0.45 mV rms, 3.9 mV peak to peak | 1 V and 10 V, 20 MHz, over 20 µs, 10 µF at the posts, 1x probe, nothing connected. 0.51 mV rms at 5 V, 0.59 at 15 V |
| **Load step dip** | 10 mV | 3.3 V, 0.3 A step |
| **Load step dip** | 16 mV | 5 V, 1 A step |
| **Load step dip** | 35 mV | 12 V, 1 A step |
| **Drop at the posts** | 29 to 30 mV | 2.9 A, without sense wires |
| **Remote sense** | Within 0.5 mV of the set value | 4 V, 18 mV lost in the leads, steady current |
| **Remote sense, most** | 1 V added | From 0.5 V set voltage |
| **Ripple** | Up to 6.1 mV peak to peak | 1 to 15 V, 0 to 2.9 A, 20 MHz, noise of the oscilloscope included |
| **Own capacitor** | 44 µF | |

### Measurement
| Figure | Value |
|---|---|
| **Converter** | 16 bit |
| **Current samples** | 800,000 a second. The app takes the mean of two: 400,000 points |
| **Current resolution** | 5 nA, the step of a point in the Low range |
| **Voltage points** | 200,000 a second |
| **Range change** | Typically under 15 µs to a coarser range. A finer range is used once the reading is steady |
| **After a load goes** | The Low reading is within 10 % after 0.1 to 1.7 ms |
| **After a step down in voltage** | Low can take some hundred milliseconds to come back |
| **Output at a range change** | Moves by some millivolts, about 17 mV for under 0.5 ms with 10 mA pulses |
| **Zero** | At every start, then every 30 min while the output is off |

| Range | Shunt | Up to | Ends can be set | Voltage lost at the end | One ADC step |
|---|---|---|---|---|---|
| **Low** | 200 Ω | 400 µA | 200 to 450 µA | 80 mV, 90 mV at 450 µA | 9.5 nA |
| **Mid** | 2 Ω | 20 mA | 20 to 50 mA | 40 mV, 100 mV at 50 mA | 954 nA |
| **High** | 20 mΩ | 3 A | | 60 mV | 95 µA |

The voltage is regulated after the shunts, so the loss in them does not reach the device.

### Noise
24 V DC supply, rms, nothing connected, 8.25 V in the Low range.

| Points a second | Low | Mid | High |
|---|---|---|---|
| 400,000 | 1.0 µA | 29 µA | 1.75 mA |
| 100,000 | 0.93 µA | 23 µA | 0.73 mA |
| 10,000 | 0.90 µA | 7.3 µA | 180 µA |
| 1,000 | 0.69 µA | 1.0 µA | 56 µA |
| 100 | 0.33 µA | 0.30 µA | 16 µA |
| 10 | 35 nA | 60 to 90 nA | 3.5 to 6.2 µA |

Noise in the Low range grows with the set voltage.

### Accuracy
Typical, at room temperature after calibration, against a 6.5 digit multimeter. Share of the reading plus a fixed part.

| Range | Result | Conditions |
|---|---|---|
| **Low** | ±(0.1 % + 0.1 µA) | Up to 200 µA |
| **Mid** | ±(0.1 % + 10 µA) | Up to 50 mA |
| **High** | ±(0.1 % + 0.5 mA) | Up to 3 A |
| **Set voltage** | ±(0.02 % + 0.5 mV) | 0.2 to 15 V, nothing connected, remote sense off |
| **Voltage reading** | ±(0.02 % + 0.5 mV) | 0.1 to 15 V |

Zero with nothing connected, after the unit has zeroed: Low within 40 nA from 1 to 5 V, Mid about 1 to 2 µA, High within about 50 µA.

### Protection
{tight}
| Figure | Value |
|---|---|
| **Over-voltage trip** | 0.1 to 16 V |
| **Over-current trip** | 1 mA to 3.3 A, delay 0 to 1 s, 5 ms at first |
| **At the limit** | Hold current, fold back to 100 mA under about 1 V with a try each second, or turn off after 1 ms to 10 s |
| **Discharge** | 94 Ω across the output, 1 to 10 s, stops under 0.5 V |
| **Start** | The output is always off |

### Trigger, sequence and logic
{tight}
| Figure | Value |
|---|---|
| **Trigger pulse out** | Delay 0 to 100 ms, width 3 µs to 100 ms |
| **Trigger terminal** | 2-pole. In up to 10.8 V either way. Out 3.3 V through 220 Ω |
| **Sequence** | 256 steps, from 250 µs, 10,000 repeats |
| **Logic lines** | 8, each in or out, 3.3 to 5.5 V on VCC_EXT |
| **UART, I2C, SPI** | 3100 baud to 12.5 Mbaud, 10 kHz to 1 MHz, 781.25 kHz to 50 MHz |

### Connections
{tight}
| Figure | Value |
|---|---|
| **Supply** | USB-C PD 20 or 21 V at 3 A or more, or 24 V DC |
| **USB** | USB-B 3.0, 5 Gbit/s, or 480 Mbit/s on a USB 2.0 port |
| **Network** | 10 or 100 Mbit Ethernet, DHCP or fixed address |
| **Protocols** | HTTP, SCPI, HiSLIP, raw samples |
| **Display** | 3.5", 480 x 320, 22 keys, POWER, knob. Full instrument only |
| **Card** | microSD, FAT32, inside |
| **App** | A current Chrome, Edge, Firefox or Safari, on a large screen or a phone |
