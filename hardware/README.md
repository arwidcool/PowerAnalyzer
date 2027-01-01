# Hardware

PowerAnalyzer is two circuit boards in a 3D printed case. Everything to build it is here. The same project is on [OSHWLab](https://oshwlab.com/arwidvasilev/project_ouufawou).

Start with the [build guide](BUILD-GUIDE.md): order, solder, first power-up, programming, first start.

| Folder | What is in it |
|---|---|
| [Main board](main-board/README.md) | Gerbers, bill of materials, part positions, schematic, netlist, 3D model |
| [Front panel](front-panel/README.md) | The same for the front panel board |
| [EasyEDA project](easyeda/README.md) | Both boards, to open and edit |
| [Circuits](circuits/README.md) | The analog sections, to open and run |
| [Full case](case-full/README.md) | Six printed parts |
| [Standalone case](case-standalone/README.md) | Three printed parts |
| [Knob](knob/README.md) and [feet](feet/README.md) | For the full case |
| [Key mat moulds](keypad-moulds/README.md) | To cast the silicone keys, with a [casting guide](keypad-moulds/CASTING-GUIDE.md) |
| [Copper tape jig](jigs/copper-tape-jig/README.md) | Drills and marks the key contacts |

How to connect and use the finished unit is in the [hardware manuals](../docs/manuals/README.md).

![System block diagram: power path, analog control, measurement, processor and front panel](../docs/readme/diagrams/block-diagram.svg)

The analog sections are drawn as [circuits you can open and run](circuits/README.md).

## Boards

| Board | Revision | Parts | What is on it |
|---|---|---|---|
| Main board | V1.0 | 421 | Power input, pre-regulator, linear output stage, three current ranges, 16-bit ADC, CH32H417, USB 3.0, Ethernet, microSD |
| Front panel | V1.0 | 187 | CH32V203, 22 keys and POWER, knob, 25 RGB lights, buzzer, clock cell, 3.5 inch 480 × 320 display |

The part counts do not include the display, key mats, cables or case.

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

Build the main board from the V1.0 order files with these values. Change them in the order files before you order, and only the added parts are left to solder by hand.

| Where | Fit | What it does |
|---|---|---|
| C39 | 1 nF instead of 100 pF | Voltage control loop |
| Across R45 | Add 3.3 nF | Voltage control loop |
| Across C36 and C37, on `VPRE` | Add a 91 µF electrolytic and two 22 µF ceramic capacitors, each for 25 V or more, minus of the electrolytic to `GND` | Steady pre-regulator output |
| C43 | 100 pF instead of 47 pF | Pre-regulator tracking |
| Across R58, from `VLDO` to `COS_ADJ` | Add 100 Ω, 100 Ω and 470 nF in series | Low noise in the Low range |
| R55 | 100 kΩ instead of 10 kΩ | Low noise in the Low range |
| Voltage amplifier minus input to C39 pad 2 | Add 47 pF | Low noise in the Low range |
| Voltage amplifier minus input to `GND` | Add 3 kΩ and 47 nF in series | Low noise in the Low range |
| From `CC_OUT` to `COS_ADJ` | Add a BAT54, anode at `CC_OUT`, and 100 Ω in series | Current limit with the noise parts fitted |
| Q13 | Leave out, or take off | The current limit holds the current you set |
| Q19 | AO3400A instead of 2N7002 | Drives the range switches |
| R107 | 220 Ω instead of 220 kΩ | The Low range settles fast |
| R108 | 4.7 kΩ instead of 470 kΩ | The Low range settles fast |
| C101 | 100 nF instead of 47 nF | Comparator input filter |
| R80, R81 | 0 Ω, fitted | USB 2.0 data lines |
| Under the board at U13 | Heatsink | Cools the linear output stage |

The voltage amplifier minus input is the end of R55 that is not on C39.

Tell the unit once that the new R107 and R108 are fitted: send the SCPI command `CURR:RANG:PART NEW`. The unit keeps the setting, also after a factory reset.

Front panel, only for a unit with a case fan:

| Where | Fit | What it does |
|---|---|---|
| R30 | 1 kΩ instead of 2.2 kΩ | Reads the speed of a slow fan |
| R36 | 3.3 MΩ instead of 2.2 MΩ | Reads the speed of a slow fan |

## Cases

Both cases are 3D printed.

### Full instrument

Main board and front panel in a tall black case with no screws on the front.

![Render of the full instrument case](../docs/readme/case-full.jpg)

| Printed part | What it is |
|---|---|
| Bottom frame | Carries the main board on four standoffs |
| Front frame | Holds the display, the front panel board and the key mats |
| Left and right rails | The sides of the frame |
| Back cover | The rear |
| Top U | Top and sides in one piece |
| Knob | On the encoder |
| Feet | Under the case |

| Mains part | Where |
|---|---|
| WX-DC2412, AC to DC module, 24 V, 4 A, 106.5 × 57 mm | On four posts at the rear of the bottom frame. Its 24 V goes to the DC screw terminal of the main board |
| IEC C14 inlet with fuse drawer and switch, cut-out 27.4 × 47.2 mm | In the back cover, two M3 screws |

**Mains voltage is dangerous.** Only a person qualified for mains wiring does this part. Unplug the unit before you open the case. The module keeps a charge after unplugging.

Screws and inserts are listed with the [print files](case-full/README.md).

| Cable | Where |
|---|---|
| 7 wires, 1.0 mm pitch plugs, pin 1 to pin 1, 150 mm | CN5 on the main board to CN1 on the front panel |
| 20 way flat cable, 1.0 mm pitch, 120 mm, contacts on opposite sides | FPC1 on the main board to FPC2 on the front panel |
| Two leads with 4.8 mm receptacles | [POWER switching](BUILD-GUIDE.md#3-link-the-power-tabs) |

The keys are two silicone mats, cast in printed moulds, with a conductive contact under each key. [How to cast them](keypad-moulds/CASTING-GUIDE.md). Print the case in PETG or similar with walls of 2 mm or more.

![Render of the case parts apart, with both boards, the AC to DC module, the mains inlet, the key mat and the knob](../docs/readme/case-full-exploded.jpg)

Assembly order:

1. Press the heat-set inserts into the printed parts.
2. Screw the main board to the four standoffs of the bottom frame.
3. Lay the key mats and then the front panel board into the front frame from behind. Fix the board with the M2 screws.
4. Fit the left and right rails behind the front frame.
5. Join the front frame to the bottom frame.
6. Connect the cables and press the knob on.
7. Connect a USB-C charger, press POWER and try every key. Take the charger away.
8. Fit the AC to DC module, the inlet and the back cover.
9. Put the top U on last and fix it from the sides and the back.
10. Fit the feet.

The hardware manual shows each step under [Put the case together](../docs/manuals/PowerAnalyzer-Hardware-Manual.pdf).

### Standalone

The main board alone in a small flat black case. It runs from USB-C PD and is used from the app over USB or Ethernet. Ports: output posts, sense, trigger and logic on the front, USB-C, USB 3.0 and Ethernet on the side.

![Render of the standalone PowerAnalyzer](../docs/readme/case-standalone.jpg)

Its case has a base, a lid and a front plate. [Print files and hardware](case-standalone/README.md).

Assembly order:

1. Press the three M2 inserts into the lid.
2. Put the main board into the base on the centring pin.
3. Fit the front plate.
4. Push the lid on until it snaps.
5. Fit the three M2 × 20 screws from below.
