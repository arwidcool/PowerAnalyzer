# Front panel board, V1.0

2 layers, 100 x 140 mm. All parts of the bill of materials go on the back, only the knob encoder SW18 on the front.

| File | What it is |
|---|---|
| `front-panel-gerber.zip` | Gerber and drill files |
| `front-panel-bom.csv` | Bill of materials |
| `front-panel-pick-and-place.xlsx` | Part positions for assembly |
| `front-panel-schematic.pdf` | Schematic, 4 sheets |
| `front-panel-netlist.tel` | Netlist, Allegro format |
| `front-panel-step.zip` | 3D model of the assembled board, STEP |

Not in the bill of materials:

| Item | What it is |
|---|---|
| LCD1 | Display ER-TFT035-6, 3.5 inch, 480 × 320, without touch |
| CR2032 | Coin cell for the clock, in U8 |
| SW3 to SW17, SW19 to SW26 | Key contacts of the board itself, pressed by the [key mats](../keypad-moulds/README.md) |
| R14, R16, R21 | Leave empty |
| Fan on H1 | Optional, 5 V, 2 wires |
| Temperature sensor on H2 | Optional, NTC 10 kΩ, B 3950. The print on the board says 100K |
