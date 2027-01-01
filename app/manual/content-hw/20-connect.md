@@ contacts | Connectors and contacts | Contacts | reference
> The front connectors as you see them, and every contact of the others.

### Front connectors
![hw-contacts](The front connectors from the front. Upper and lower row of the logic port as they stand on the unit.){w=174}

{tight}
| Connector | Left | Right |
|---|---|---|
| **Trigger** | Ground | Signal |
| **Sense** | Sense minus | Sense plus |
| **Posts** | Black, output minus | Red, output plus |

### Lever terminals
Trigger and sense have an orange lever over each contact.
1. Strip the end of a wire of 26 to 20 AWG.
2. Press the lever, push the wire in and let go.
  => The wire holds when you pull at it.

### Output posts
Both posts take a 4 mm plug from the front. Push it in to the end.

### Logic port
2 x 5 pins, 2.54 mm pitch. Pin 1 is in the lower row at the left. Odd pins are in the lower row, even pins in the upper row.

{pins}
| Pin | Row | Signal | UART | SPI | I2C |
|---|---|---|---|---|---|
| 1 | Lower | D6 | TX | | |
| 2 | Upper | D7 | RX | | |
| 3 | Lower | D0 | | CS | |
| 4 | Upper | D1 | | SCK | |
| 5 | Lower | D2 | | MISO | |
| 6 | Upper | D3 | | MOSI | |
| 7 | Lower | D4 | | | SDA |
| 8 | Upper | D5 | | | SCL |
| 9 | Lower | GND | | | |
| 10 | Upper | VCC_EXT | | | |

Each line is an input until a program makes it an output. The names in the last three columns are the lines of each bus. TX is an output of the unit, RX an input.

!caution Two outputs on one wire. | A line set as an output must not meet an output of your device. The port has no resistors in series.

### Data and power connectors
| Connector | Type | Carries |
|---|---|---|
| **USB-B** | USB 3.0 standard B | Data, 5 Gbit/s, or 480 Mbit/s with USB 2.0. No power for the unit |
| **USB-C** | Receptacle, power only | 20 V or 21 V from a USB-C PD charger |
| **Ethernet** | RJ45 | 10 or 100 Mbit |
%full
| **Mains** | IEC C14 socket with fuse drawer and switch, at the back | Mains voltage to the module inside |
%end

### Inner connectors
| Connector | Type | For |
|---|---|---|
%full
| **24 V DC** | 2-pole screw terminal, 8.25 mm pitch. Pin 1 plus, pin 2 minus | Output of the mains module |
| **Link** | 7 pins, 1.0 mm pitch | Front panel board |
| **Display** | 20 way flat cable, 1.0 mm pitch | Front panel board |
| **POWER loop** | Two 4.8 mm tabs | Supply to and from the front panel |
%end
%solo
| **POWER loop** | Two 4.8 mm tabs | Joined with each other, so the unit is on with power |
%end
| **Card** | microSD, FAT32 | The web app and its files |
| **Debug header** | 2 x 4 pins, 2.54 mm | Developers. Labels are printed on the board |

The debug header has, in the row at the front, DIO, CLK, TX and RX, and in the row behind it GND, 3V3, RST and GND. Leave 3V3 open.

@@ device | Connect a device | A device | howto
> Two wires are enough for most work. Add two sense wires when the current is high or the voltage must be exact at the device.

### Order of work
1. Turn the output off.
2. Take batteries, programmers and other supplies off your device.
3. Set the voltage, and a current limit a little over what the device takes.
4. Connect minus, then plus.
5. Turn the output on and look at the state: **CV** is normal. **CC** means the device takes the whole limit.

!caution Connect with the output off. | The unit has 44 µF at its output, charged to the set voltage. A device put on a live output gets this charge at once.

### Two wires
![hw-two-wire](Two wires. The voltage at the device is lower than at the posts by the drop in both leads.){w=150}

%full
![hw-leads-full](Two leads from the posts to a board.){w=118}
%end
%solo
![hw-leads-solo](Two leads from the posts to a board.){w=118}
%end

Use short, thick leads and twist them. The unit measures and holds the voltage at its own posts. For more than one device, run a pair of leads to each. The unit measures the sum of all currents.

### Drop in the leads
Voltage lost for each metre between unit and device, plus and minus lead together. Copper at 20 °C, calculated.

| Wire | Copper | 0.1 A | 1 A | 3 A |
|---|---|---|---|---|
| 26 AWG | 0.13 mm² | 27 mV | 268 mV | 804 mV |
| 24 AWG | 0.20 mm² | 17 mV | 168 mV | 505 mV |
| 22 AWG | 0.33 mm² | 11 mV | 106 mV | 318 mV |
| 20 AWG | 0.52 mm² | 7 mV | 67 mV | 200 mV |
| 18 AWG | 0.82 mm² | 4 mV | 42 mV | 126 mV |
| 16 AWG | 1.3 mm² | 3 mV | 26 mV | 79 mV |
| 14 AWG | 2.1 mm² | 2 mV | 17 mV | 50 mV |

The unit itself loses about 30 mV at 2.9 A between its regulator and the posts. Plugs and clips add their own drop.

**Example.** A board at 0.5 m on 22 AWG wire takes 1 A. It gets 106 mV x 0.5 = 53 mV less than the posts have.

### Four wires
![hw-four-wire](Four wires. The sense wires carry the voltage of the device back to the unit.){w=150}

%full
![hw-sense-full](Sense wires at the board, on the same two points as the power leads.){w=118}
%end
%solo
![hw-sense-solo](Sense wires at the board, on the same two points as the power leads.){w=118}
%end

1. Turn the output off.
2. Connect the power leads to the device.
3. Run a thin wire from **sense plus** to the plus terminal of the device, and one from **sense minus** to its minus terminal. Twist the two.
4. Turn on **Remote sense**[[full: under SETUP, OUTPUT, or in the app]][[solo: in the app, in the left pane under **Output**]].
5. Turn the output on.
  => The voltage shown is the voltage at the device.
  !! Fault *"Sense"* | The leads lose more than 1 V. The unit went back to its own posts.
  !! The voltage at the device is low, no fault | A sense wire is off. The unit then holds the voltage at its own posts.

| Rule | Value |
|---|---|
| Most the unit adds for the leads | 1 V |
| Works from a set voltage of | 0.5 V |
| Follows the current | 100 times a second |
| Over-voltage trip | At least 0.1 V over the set voltage plus the drop |
| Sense wires not used | Leave the terminal empty and **Remote sense** off |

### Small currents
| Do | Why |
|---|---|
| Let the unit warm up for 20 minutes | The zero settles |
| Zero with the device taken off | Leakage of the leads counts as zero |
| Take programmers, serial cables and probes off the device | They feed current in or take it |
| Keep the leads short and twisted, away from mains cables | Less hum |
| Wait some seconds after a change of voltage | The capacitor of the unit settles |
| Keep the board and the leads clean and dry | A film of dirt leaks |

There is no guard contact. For the noise at each rate see <<specs#Noise>>.

@@ signals | Trigger and logic port | Signals | howto
> The trigger terminal takes a pulse in or gives one out. The logic port shows eight lines of your device beside the current.

### Trigger
| | In | Out |
|---|---|---|
| **Level** | 3.3 V logic | 3.3 V through 220 Ω |
| **Load** | | An input of 1 MΩ. Into 50 Ω only 0.6 V are left |
| **Edge** | Rising or falling | Pulse of 3 µs to 100 ms |
| **Delay** | | 0 to 100 ms |
| **Can** | Arm a capture, set a mark, start or stop a recording, set the voltage, switch the output, start a sequence | Mark a trigger, a recording, the output, the limit, a sequence step or a fault |

The terminal is made for up to 10.8 V, plus or minus. Edges get the time of the current samples.

1. Connect the ground of the other instrument to the left contact.
2. Choose **In** or **Out** for the trigger port in the app[[full:, or under SETUP, SYSTEM, Front panel]].
3. Connect the signal to the right contact.

### Logic inputs
1. Connect **GND**, pin 9, to the ground of your device.
2. Connect **VCC_EXT**, pin 10, to the logic supply of your device, 3.3 to 5.5 V.
3. Connect the lines you want to see to D0 to D7.
4. Turn on **Logic port** in the app[[full: or **LOGIC** under SETUP, I/O]].

!caution VCC_EXT first. | Never drive a line above VCC_EXT, and never without it.

Logic under 3.3 V needs a level shifter. VCC_EXT takes a small current: for sleep current, feed it from another source.

@@ host | USB and Ethernet | Computer | howto
> The unit serves its own app. Connect one cable and open an address in a browser. Nothing to install.

%full
![hw-net-full](USB-B to the computer, or Ethernet to the router.){w=132}
%end
%solo
![hw-net-solo](USB-B to the computer, or Ethernet to the router.){w=132}
%end

### USB
1. Connect USB-B to the computer. A USB 3.0 port and cable are fastest, USB 2.0 works too.
2. Open `http://10.77.0.1` in a browser.
  => The app opens.

The unit shows up as a network adapter. USB-B carries data only, so the unit needs its own supply.

### Ethernet
1. Connect the unit to your router or switch.
%full
2. Press SETUP, then SYSTEM, and open **Network**. Read the **IP address**.
3. Open this address in a browser on the same network.
%end
%solo
2. Open `http://poweranalyzer-xxxx.local` in a browser on the same network. The last four signs belong to your unit.
3. If the name does not work, find the address in the device list of your router, or connect by USB and look under {Settings > Network}.
%end
  => The app opens.

The unit gets its address by DHCP. A fixed address is set under **Network**.

!caution No password. | Anyone on the same network can set the voltage and switch the output on. Set a **Voltage ceiling** and a **Current ceiling**, or use USB.

### Which one
| | USB | Ethernet |
|---|---|---|
| **Distance** | A few metres | As far as your network |
| **Ground** | Joins the black post to the computer | Not joined with an unshielded cable |
| **Full sample rate** | Yes | Yes |
| **Both together** | Yes, one program reads the samples | |

### Ports for programs
| Port | For | Programs at a time |
|---|---|---|
| 80 | The app | One in control, others view |
| 5025 | SCPI | 3 |
| 4880 | HiSLIP, for VISA | 2 |
| 5026 | Raw samples | 1 |
