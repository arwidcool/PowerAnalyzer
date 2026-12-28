# Hardware

PowerAnalyzer is two circuit boards in a 3D printed case. The bill of materials is on the [OSHWLab project page](https://oshwlab.com/arwidvasilev/project_vmssunlh).

![System block diagram: power path, analog control, measurement, processor and front panel](../docs/readme/diagrams/block-diagram.svg)

The analog sections are drawn as [circuits you can open and run](circuits/README.md).

## Boards

| Board | Revision | Parts | What is on it |
|---|---|---|---|
| Main board | V1.0 | 421 | Power input, pre-regulator, linear output stage, three current ranges, 16-bit ADC, CH32H417, USB 3.0, Ethernet, microSD |
| Front panel | V1.0 | 187 | CH32V203, 22 keys and POWER, knob, 25 RGB lights, buzzer, clock cell, 3.5 inch 480 × 320 display |

The part counts do not include the display, key mat, cables or case.

![Render of the PowerAnalyzer main board](../docs/readme/board-main.jpg)

### Main parts

| Job | Part |
|---|---|
| Main processor | WCH CH32H417QEU6 |
| Panel processor | WCH CH32V203C8T6 |
| Fast ADC | 3PEAK TPC51701, 16 bit, 1 MSPS |
| Voltage set DAC | TI DAC8551, 16 bit |
| Reference | ADR3425, 2.5 V |
| Current amplifiers | 3 × TI INA240A1 |
| Shunts | 20 mΩ, 2 Ω, 200 Ω |
| Pre-regulator | TI LMR51450 |
| Linear output stage | COS29752 |

## Fit these values on a V1.0 board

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

## Cases

Both cases are 3D printed.

### Full instrument

Main board and front panel in a tall black case with no screws on the front.

![Render of the full instrument case](../docs/readme/case-full.jpg)

| Printed part | What it is |
|---|---|
| Bottom frame | Carries the main board on four standoffs |
| Front frame | Holds the display, the front panel board and the key mat |
| Left and right rails | The sides of the frame |
| Back cover | The rear |
| Top U | Top and sides in one piece |
| Knob | On the encoder |
| Feet | Under the case |

| Fastener or cable | Where |
|---|---|
| M3 × 4 heat-set inserts, 4.2 mm outside | In the printed parts |
| M3 × 6 screws | The frames, and the top U from the sides |
| M2 × 4 screws in M2 inserts, 3.2 mm outside | Front panel board, four places |
| 7 pin flat cable, 1.0 mm pitch, 150 mm | Link between the boards |
| 20 way flat cable, 0.5 mm pitch, 120 mm, contacts on opposite sides | Display |
| Two leads with 4.8 mm tabs | POWER switching |

The keys are one silicone mat, cast in printed moulds, with a conductive contact under each key. Print the case in PETG or similar with walls of 2 mm or more.

![Render of the case parts apart, with both boards, the key mat and the knob](../docs/readme/case-full-exploded.jpg)

Assembly order:

1. Press the heat-set inserts into the printed parts.
2. Put the main board on the four standoffs of the bottom frame.
3. Lay the key mat and then the front panel board into the front frame from behind. Fix the board with the M2 screws.
4. Fit the left and right rails.
5. Join the front frame and the back cover to the bottom frame from below.
6. Connect the cables.
7. Put the top U on last and fix it from the sides.

### Standalone, coming soon

The main board alone in a small flat black case. It runs from USB-C PD and is used from the app over USB or Ethernet. Ports: output posts, sense, trigger and logic on the front, USB-C, USB 3.0 and Ethernet on the side.

![Render of the standalone PowerAnalyzer](../docs/readme/case-standalone.jpg)

Coming: the standalone, a mains module for the full case.
