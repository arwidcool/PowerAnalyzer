@@ cases | The cases | Cases | howto
> The printed parts, the hardware that holds them and the order of assembly, for both cases.

### The full instrument case
A tall black case with no screws on the front. It holds the main board and the front panel.

![case-full](Render of the full instrument case.){w=130 pdf}

| Printed part | What it is |
|---|---|
| **Bottom frame** | Carries the main board on four standoffs |
| **Front frame** | Holds the display, the front panel board and the key mats |
| **Left rail**, **Right rail** | Behind the front frame, take the screws of the top cover |
| **Back cover** | The rear, with the cut-outs |
| **Top cover** | The top and sides over everything |
| **Knob** | On the encoder |
| **Feet** | Under the case |

| Mains part | Where |
|---|---|
| AC to DC module WX-DC2412, 24 V, 4 A | Four posts at the rear of the bottom frame |
| IEC C14 inlet with fuse drawer and switch | In the back cover, two M3 screws |

| Fastener | Where |
|---|---|
| M3 heat-set inserts, M3 x 4, 4.2 mm outside | In the printed parts |
| M3 x 6 screws | The frames, and the top cover from the sides |
| M2 x 4 screws in M2 inserts, 3.2 mm outside | The front panel board, four places |

Print in black PETG or similar, with walls of 2 mm or more. The vents are 45 degree slots, low at the sides and high at the top. The case is 107 mm wide, 243 mm deep and 179 mm high.

The keys sit on two silicone mats, cast in moulds, with a conductive contact under each key.

### Set the inserts
![hw-insert](An insert going into a printed part, cut open.){w=150 pdf}

1. Heat the soldering iron to a temperature for PETG, about 230 °C.
2. Put an insert on its hole and press it in slowly, straight down.
  => The insert sits flush with the surface.
  !! It tilts | Heat it again and straighten it before the plastic cools.

!warning Hot parts. | The iron and the inserts burn. Let a part cool before you handle it.

### Put the full case together
![case-full-exploded](Render of the case parts apart, with the AC to DC module and the mains inlet at the left.){w=150 pdf}

1. Set the inserts in all printed parts.
2. Put the main board on the four M3 standoffs of the **Bottom frame**.
3. Lay the silicone mats and then the front panel board into the **Front frame** from behind. Fix the board with four M2 x 4 screws.
  => Every key moves freely and returns.
4. Fit the AC to DC module on its posts and the inlet in the **Back cover**. Mains wiring is for a qualified person only.
5. Fit **Left rail** and **Right rail** after the panel.
6. Fix the **Front frame** and the **Back cover** to the **Bottom frame**.
7. Connect the cables, see below.
8. Put the **Top cover** on last, from above, with M3 screws from the sides.

| Cable | What it connects |
|---|---|
| 7 pin, 1.0 mm pitch, 150 mm | The link between the boards, pin 1 to pin 1. Fit it first, it carries the ground |
| 20 way, 1.0 mm pitch, 120 mm, contacts on opposite sides | The display |
| Two leads with 4.8 mm tabs | The POWER loop, U1 to U1 and U2 to U2 |

![case-full-open](Render of the open case with the boards in place, the top cover lifted off.){w=130 pdf}

!note Check before you close. | Connect the supply and press POWER with the top cover off. The display starts and every key answers. Do not touch the boards. The heatsink gets hot.

### The standalone case
A small flat black case with orange and white inlays, 112 x 115 x 41 mm.

![case-standalone-exploded](Render of the standalone case parts apart.){w=130 pdf}

| Part | What |
|---|---|
| **Base** | Holds the main board on a centring pin |
| **Front plate** | The front, around the ports |
| **Lid** | Closes the case with snap ridges |
| Fasteners | Three countersunk M2 x 20 screws in M2 x 3.2 x 3 inserts |

Print in PETG with a 0.4 mm nozzle and 0.2 mm layers, in black, orange and white.

1. Set the three M2 inserts in the **Lid**.
2. Put the main board into the **Base** on the centring pin.
3. Fit the **Front plate**.
4. Put the **Lid** on until the snap ridges hold.
5. Fit the three M2 x 20 screws from below.

### Fit these values on a V1.0 board
!warning Power off. | Unplug USB-C, USB-B and 24 V before you solder.

Build the main board from the V1.0 order files with these values.

| Where | Fit | What it does |
|---|---|---|
| C39 | 1 nF instead of 100 pF | Voltage control loop |
| Across R45 | Add 3.3 nF | Voltage control loop |
| Across C36 and C37, on `VPRE` | Add a 91 µF electrolytic and two 22 µF ceramic capacitors | Steady pre-regulator output |
| C43 | 100 pF instead of 47 pF | Pre-regulator tracking |
| Across R58, from `VLDO` to `COS_ADJ` | Add 100 Ω, 100 Ω and 470 nF in series | Low noise in the Low range |
| R55 | 100 kΩ instead of 10 kΩ | Low noise in the Low range |
| Voltage amplifier minus input to C39 pad 2 | Add 47 pF | Low noise in the Low range |
| Voltage amplifier minus input to `GND` | Add 3 kΩ and 47 nF in series | Low noise in the Low range |
| From `CC_OUT` to `COS_ADJ` | Add a BAT54, anode at `CC_OUT`, and 100 Ω in series | Current limit with the noise parts fitted |
| Q13 | Leave out | The current limit holds the current you set |
| Q19 | AO3400A instead of 2N7002 | Drives the range switches |
| R107 | 220 Ω instead of 220 kΩ | The Low range settles fast |
| R108 | 4.7 kΩ instead of 470 kΩ | The Low range settles fast |
| C101 | 100 nF instead of 47 nF | Comparator input filter |
| R80, R81 | 0 Ω, fitted | USB 2.0 data lines |
| Under the board at U13 | Heatsink | Cools the linear output stage |

The voltage amplifier minus input is the end of R55 that is not on C39.

With R107 and R108 fitted, tell the unit once: send the SCPI command `CURR:RANG:PART NEW`. The unit keeps the setting, also after a factory reset.

### The analog sections as circuits
The folder `hardware/circuits` of the repository has 33 circuits of the analog sections. Open them in BetterSPICE and run them.
