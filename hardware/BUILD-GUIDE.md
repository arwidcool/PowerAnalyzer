# Build guide

From bare boards to a unit that measures. Read it once before you order.

## 1. Order the boards

| Board | Gerbers | Parts | Positions |
|---|---|---|---|
| Main board | `main-board/main-board-gerber.zip` | `main-board/main-board-bom.xlsx` | `main-board/main-board-pick-and-place.xlsx` |
| Front panel, full instrument only | `front-panel/front-panel-gerber.zip` | `front-panel/front-panel-bom.csv` | `front-panel/front-panel-pick-and-place.xlsx` |

Main board: 4 layers, 1.6 mm, stackup JLC04161H-3313. All parts are on the top side.

Front panel: 2 layers. Its parts are on the back. The knob encoder SW18 sits on the front. The display and the coin cell are not in the BOM, see [Front panel board](front-panel/README.md).

These BOMs hold the V1.0 order values. [`main-board-bom-as-built.xlsx`](main-board/main-board-bom-as-built.xlsx) lists what a working main board carries, with every change in orange.

## 2. Fit the changed values

Work through [Fit these values on a V1.0 board](README.md#fit-these-values-on-a-v10-board) before the first power-up. Check for solder bridges.

## 3. Link the power tabs

The main board switches on through its two 4.8 mm tabs, U1 and U2.

| Unit | Connect |
|---|---|
| Standalone | A short wire from U1 to U2. The unit is on as soon as it has power |
| Full instrument | U1 to U1 of the front panel, and U2 to U2. First connect the 7 wire link cable: it carries the ground |

For steps 4 and 5 use the short wire on both units.

## 4. First power-up, main board alone

Use a 24 V bench supply with the current limit at 0.3 A. Connect it to the DC screw terminal U4: seen from the front, minus is left and plus is right. Check the polarity twice. Link U1 and U2. Connect nothing else.

All six supply lights come on: VIN, 12V, 5V3, 5V, 3V3 and 1V2. Then measure against H1 pin 2, which is `GND`.

| Net | Measure at | Right |
|---|---|---|
| `+5.3V` | C27 | About 5.3 V, never over 5.45 V |
| `+3.3V` | H1 pin 4 | 3.15 to 3.45 V |
| `+1.23V` | C24 | 1.20 to 1.26 V |
| `+12V` | U3 pin 3 | About 12 V |
| `+2.5_VREF` | C115 | 2.499 to 2.501 V |
| `INA_REF` | C96 | About 50 mV, measured across C96 |
| `VLDO` | U13 pin 4 | About 0 V |

Switch off at once if the supply stays in its limit for more than 2 s, a voltage is wrong or a part gets hot.

## 5. Program the boards

A blank board needs a WCH-LinkE programmer. Program the main board first, with no cable in USB-B: USB-B shares the programming lines.

| Board | Header | Pins | How |
|---|---|---|---|
| Main board | H1 | SWDIO 1, GND 2, SWCLK 3, RST 6 | [Main board firmware](../firmware/main-h417/README.md#put-it-on-a-board) |
| Front panel | H3 | SWDIO 1, GND 2, SWCLK 3, RST 6 | [Front panel firmware](../firmware/front-panel-v203/README.md) |

To program the front panel, switch the supply off, take the short wire off and connect the panel as in step 3. Connect the programmer to H3 and switch the supply on again. A blank panel keeps the main board off until it is programmed. If the panel gets no power, swap the two leads.

After that both boards update from the app.

## 6. Prepare the memory card

Format a microSD card as FAT32. Copy these to its top folder, then put the card in the main board:

- All files from the zip of the [latest release](https://github.com/arwidcool/PowerAnalyzer/releases/latest)
- [`FONTS.BIN`](../firmware/main-h417/sdcard/FONTS.BIN), for the display

## 7. First start

1. Power the main board from 24 V with the current limit at 1 A.
2. Connect USB-B to a computer and open `http://10.77.0.1`.
3. Wait until the unit has zeroed its ranges.
4. Send `CURR:RANG:PART NEW` in the Console tab. It tells the unit that the new R107 and R108 are fitted.
5. Send `*TST?`. The answer is 0 when every start check passed.
6. Set 5 V and 100 mA. Switch the output on with nothing connected and measure the posts with a multimeter.
7. Connect a 1 kΩ resistor. The unit shows about 5 mA.

Raise the supply limit to 3.5 A for full power.

## 8. Calibrate

A new board needs its own calibration. Follow the chapter Calibration in the [hardware manual](../docs/manuals/README.md). You need a good multimeter.

## 9. Put it in its case

- [Full instrument](README.md#full-instrument), with the [key mats](keypad-moulds/CASTING-GUIDE.md)
- [Standalone](README.md#standalone)

**Mains voltage is dangerous.** Only a person qualified for mains wiring fits the AC to DC module and the inlet. You can leave both out and run the full instrument from USB-C.
