@@ specs | Specifications | Specifications | reference
> Figures are typical measurements, not guaranteed limits. After 20 minutes of warm-up, with a 24 V DC supply, unless another condition is given.

### Output
| Figure | Value | Conditions |
|---|---|---|
| **Voltage** | 0 to 15 V | Up to 15.2 V can be set |
| **Current** | 3 A | At 0 to 15 V set range |
| **Current, short peaks** | 5 A | For about 25 µs, into an empty capacitor |
| **Heat in the output stage** | Held at 5 W below about 4.5 V | Heat inside the unit, not output power. About 1.8 A at 2 V, 1.3 A at 1 V |
| **Quadrants** | One, source only | |
| **Voltage step** | 238 µV | |
| **Set voltage** | Within 1 mV | 0.1 to 15 V, nothing connected, settled |
| **Current limit** | 0 to 3 A | Step 839 µA |
| **Current limit, error** | Within 0.5 mA | 10 mA to 2 A, 1.5 to 12 V |
| **Ripple** | Up to 6.1 mV peak to peak | 1 to 15 V, 0 to 2.9 A, 20 MHz, noise of the oscilloscope included |
| **Output noise** | 0.45 mV rms, 3.9 mV peak to peak | 1 V and 10 V, 20 MHz, over 20 µs, 10 µF at the posts, 1x probe, nothing connected. 0.51 mV rms at 5 V, 0.59 at 15 V |
| **Drop to the posts** | 29 to 30 mV | 2.9 A, two wires |
| **Dip at a load step** | 10 mV | 0.3 A at 3.3 V |
| **Dip at a load step** | 16 mV | 1 A at 5 V |
| **Dip at a load step** | 35 mV | 1 A at 12 V |
| **Rise, 10 to 90 %** | 8 ms to 5 V, 15 ms to 12 V | Nothing connected |
| **Fall** | 9 to 3.3 V in 52 ms, 12 to 5 V in 59 ms | Nothing connected |
| **Capacitor at the output** | 44 µF | Inside, before the relay |
| **Remote sense** | Adds up to 1 V | From 0.5 V set voltage |
| **Remote sense, error** | Within 0.5 mV | 4 V, 18 mV lost in the leads, steady current |
| **Discharge** | 94 Ω | 1 to 10 s, ends under 0.5 V |

### Measurement
| Figure | Value |
|---|---|
| **Converter** | 16 bit, 1,000,000 conversions a second |
| **Current** | 800,000 samples a second. The app takes the mean of two: 400,000 points |
| **Current resolution** | 5 nA, the step of a point in the Low range |
| **Voltage** | 200,000 points a second |
| **Change to a coarser range** | Under 15 µs |
| **Zero** | At every start, then every 30 min while the output is off |

| Range | Up to | Can be set | Shunt | ADC step |
|---|---|---|---|---|
| **Low** | 400 µA | 200 to 450 µA | 200 Ω | 9.5 nA |
| **Mid** | 20 mA | 20 to 50 mA | 2 Ω | 954 nA |
| **High** | 3 A | | 20 mΩ | 95 µA |

### Accuracy
Typical, at room temperature after calibration, against a 6.5 digit multimeter. Share of the reading plus a fixed part.

| Reading | Difference | Conditions |
|---|---|---|
| **Low** | ±(0.1 % + 0.1 µA) | Up to 200 µA |
| **Mid** | ±(0.1 % + 10 µA) | Up to 50 mA |
| **High** | ±(0.1 % + 0.5 mA) | Up to 3 A |
| **Set voltage** | ±(0.02 % + 0.5 mV) | 0.2 to 15 V, nothing connected, remote sense off |
| **Voltage reading** | ±(0.02 % + 0.5 mV) | 0.1 to 15 V |
| **Zero, Low** | Within 40 nA | Nothing connected, 1 to 5 V |
| **Zero, Mid** | 1 to 2 µA | Nothing connected |
| **Zero, High** | Within 50 µA | Nothing connected |

### Noise
Rms, nothing connected, 24 V DC supply, 8.25 V in the Low range.

| Points a second | Low | Mid | High |
|---|---|---|---|
| 400,000 | 1.0 µA | 29 µA | 1.75 mA |
| 100,000 | 0.93 µA | 23 µA | 0.73 mA |
| 10,000 | 0.90 µA | 7.3 µA | 180 µA |
| 1,000 | 0.69 µA | 1.0 µA | 56 µA |
| 100 | 0.33 µA | 0.30 µA | 16 µA |
| 10 | 35 nA | 60 to 90 nA | 3.5 to 6.2 µA |

Noise in the Low range grows with the set voltage. From a USB-C charger, Low has 1.7 to 2.2 µA rms at the full rate, because of 100 Hz hum.

### Supply
| Figure | Value |
|---|---|
%full
| **Mains** | IEC C14 inlet with switch and fuse. Voltage range as the module inside, see its data sheet |
| **Mains module** | WX-DC2412, 24 V DC, 4 A |
| **24 V DC terminal**, inside | 17 to 25.5 V |
%end
| **USB-C** | USB-C PD, 21 V or 20 V, 3 A or more |
| **Fuses on the main board** | 5 A, one for each input, soldered |

### Protection
| Figure | Value |
|---|---|
| **Over-voltage trip** | 0.1 to 16 V |
| **Over-current trip** | 1 mA to 3.3 A, delay 0 to 1 s |
| **At the limit** | Hold, fold back to 100 mA under about 1 V, or turn off after 1 ms to 10 s |

### Trigger and logic
| Figure | Value |
|---|---|
| **Trigger in** | 3.3 V logic, made for up to 10.8 V plus or minus |
| **Trigger out** | 3.3 V through 220 Ω, delay 0 to 100 ms, width 3 µs to 100 ms |
| **Logic port** | 8 lines, each in or out, 3.3 to 5.5 V on VCC_EXT |
| **Buses of the logic port** | UART 3100 baud to 12.5 Mbaud, I2C 10 kHz to 1 MHz, SPI 781.25 kHz to 50 MHz, one at a time |

### Connections, controls and case
| Figure | Value |
|---|---|
| **USB** | USB-B 3.0, 5 Gbit/s, or 480 Mbit/s on USB 2.0 |
| **Ethernet** | 10 or 100 Mbit, DHCP or fixed address |
| **Protocols** | HTTP, SCPI, HiSLIP, raw samples |
| **Card** | microSD, FAT32, inside |
%full
| **Case** | 107 x 243 x 179 mm, width x depth x height, PETG. With knob, inlet and feet 107 x 264 x 189 mm |
%end
%solo
| **Case** | 112 x 115 x 41 mm, width x depth x height, PETG. With posts 124 mm deep |
%end
%full
| **Display** | 3.5 inch, 480 x 320 |
| **Controls** | 22 keys, POWER, knob with 30 steps a turn |
| **Clock** | Kept by a coin cell |
%end

@@ theory | How it works | How it works | explanation
> The path of the current from the supply to your device, and of the samples from the shunts to your screen.

### Block diagram
%full
![hw-block-full](Block diagram. Solid lines: power and control. Dashed lines: what is measured.){w=174}
%end
%solo
![hw-block-solo](Block diagram. Solid lines: power and control. Dashed lines: what is measured.){w=174}
%end

### Input
%full
The mains module makes 24 V DC. It feeds the main board like any 24 V supply. On the main board each input, 24 V and USB-C, has a fuse. Transistors let the input with the higher voltage through, limit the inrush current and are switched by the POWER key. The module and the front panel stay on while the red switch is on. A clamp takes short surges from about 26 V.
%end
%solo
The USB-C input has a fuse and a clamp for surges. The unit asks the charger for 21 V, else for 20 V, at 3 A. Until it has that, the output is blocked.
%end

### Two stages for the output
| Stage | Does |
|---|---|
| **Pre-regulator** | A switching regulator at about 1 MHz. It makes a voltage about 0.4 V over the output, and never less than about 4.8 V |
| **Linear stage** | Takes away the last 0.4 V and the ripple, and sets the exact output |

So little heat is made at most voltages. At 3 A, 0.4 V is 1.2 W. Below about 4.5 V out the pre-regulator cannot follow, the difference grows, and the heat limit begins, see <<area#Heat at low voltage>>.

### Two control loops
One loop holds the voltage, the other the current. The one that asks for less wins, so the change between CV and CC needs no program. A 16-bit converter gives the voltage loop its set value, a 12-bit converter the current loop.

A mechanical relay stands between the regulator and the red post. A second relay connects 94 Ω for a discharge.

### Measuring
The current passes three shunts in a row. Switches short the ones that are too large for the current, and an amplifier with a gain of 20 reads each shunt. The program decides on the range from every sample.

A timer in hardware starts every conversion, so no key, page or network load moves a sample. Of 1,000,000 conversions a second, 800,000 are current and 200,000 voltage. All go to the computer.

### Processors
| Processor | Work |
|---|---|
| **Main, first core** | Measuring, control, protection, USB and Ethernet |
| **Main, second core** | [[full:Drawing the display]][[solo:Not needed without a display]] |
%full
| **Front panel** | Keys, knob, lights, sound, clock, fan and the POWER switch. It runs while the unit is off |
%end

@@ size | Size and drawing | Size | reference
> Outer dimensions from the 3D model, in millimetres.

%full
![hw-dim-full](The full instrument, front and left side. Without feet.){w=174}

| Dimension | mm |
|---|---|
| Width | 107 |
| Depth of the case | 243 |
| Height of the case | 179 |
| Knob in front of the case | 16.5 |
| Posts in front of the case | 12 |
| Mains inlet behind the case | 5 |
| Feet with rubber pads | About 10 more in height |
| Main board | 100 x 100, four M3 holes |

Leave room for the plugs at the left side and for air at both sides and the back.
%end
%solo
![hw-dim-solo](The standalone, front and left side.){w=174}

| Dimension | mm |
|---|---|
| Width | 112 |
| Depth of the case | 115 |
| Height | 41 |
| Posts in front of the case | 8 |
| Main board | 100 x 100, four M3 holes |

Leave room for the plugs at the left side.
%end
