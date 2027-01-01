@@ check | Performance check | Check | howto
> Compare the unit with a multimeter. Do it when figures look wrong, and once a year if your work depends on them. About 30 minutes after warm-up.

### What you need
| Thing | What it must be |
|---|---|
| **Multimeter** | 5.5 digits or better, with a current input for 1 A. A simpler meter finds large errors only |
| **Resistors** | 27 kΩ, 1 kΩ and 47 Ω, 0.25 W or more, and 10 Ω, 10 W |
| **Leads** | Short, for 4 mm |

The tables give typical differences of the unit. Add the error of your meter at that value. They are no guarantee.

![hw-check](A: voltage, with nothing else connected. B: current, with the meter in series.){w=168}

### Before you start
1. Switch the unit and the meter on and wait 20 minutes.
2. Take everything off the posts, turn the output off and press **Zero current**.
3. Set **Range** to **Auto**, **Remote sense** to off, and the current limit to 1 A.

### Voltage
1. Connect the meter to the posts, set-up A.
2. Set each voltage, turn the output on and wait 10 s.
3. Write down the meter and the voltage the unit shows.

{fill}
| Set | Meter against set | Unit against meter | Meter reads | Unit reads |
|---|---|---|---|---|
| 1 V | Within 0.7 mV | Within 0.7 mV | | |
| 3.3 V | Within 1.2 mV | Within 1.2 mV | | |
| 5 V | Within 1.5 mV | Within 1.5 mV | | |
| 9 V | Within 2.3 mV | Within 2.3 mV | | |
| 12 V | Within 2.9 mV | Within 2.9 mV | | |

### Zero
Nothing at the posts, output on at 5 V, one reading a second.

{fill}
| Fixed range | Typical | Unit reads | Note |
|---|---|---|---|
| **Low** | Within 40 nA | | |
| **Mid** | Within 2 µA | | |
| **High** | Within 50 µA | | |

Set **Range** back to **Auto**.

### Current
1. Turn the output off. Build set-up B with the resistor of the row.
2. Set the voltage, turn the output on and wait 10 s.
3. Write down both readings.

{fill}
| Set and resistor | About | Unit against meter | Meter reads | Unit reads |
|---|---|---|---|---|
| 5 V, 27 kΩ | 185 µA, Low | Within 0.29 µA | | |
| 3.3 V, 1 kΩ | 3.3 mA, Mid | Within 14 µA | | |
| 15 V, 1 kΩ | 15 mA, Mid | Within 25 µA | | |
| 5 V, 10 Ω | 0.5 A, High | Within 1 mA | | |

!caution Hot resistor. | 10 Ω at 5 V makes 2.5 W. Do not touch it, and take it off when you are done.

The resistor sets the current, so the second column moves with its tolerance and with the meter. Only the difference between the two readings counts.

### Current limit
1. Build set-up B with 47 Ω. Set 5 V and a limit of 50 mA, **At the limit** to **Hold current** and **Short guard** to off.
2. Turn the output on.
  => The state is **CC**.
3. Write the reading down, then turn **Short guard** back on.

{fill}
| Limit | Meter against limit | Meter reads | Note |
|---|---|---|---|
| 50 mA | Within 0.5 mA | | |

### Protection and relay
| Do | You should see |
|---|---|
| Set the over-voltage trip to 4 V, set 5 V, turn the output on | The output goes off or stays off, fault *"Over-voltage"* |
| Clear the fault, set the trip back to 16 V | The fault is gone |
| Output off, meter at the posts | About 0 V |

### Result
{fill}
| Check | Date | Serial number, firmware | Meter | Result |
|---|---|---|---|---|
| 1 | | | | |
| 2 | | | | |

If a figure is far outside, repeat it with other leads. Then go to <<cal>>.

@@ cal | Calibration | Calibration | howto
> Three ways to correct the unit, from quick to complete.

### Which one
| Way | Corrects | Needs | Takes |
|---|---|---|---|
| **Zero current** | The zero of the current | Nothing at the posts | Seconds |
| **Calibrate current** | The zero at every voltage, in all ranges | Nothing at the posts | About 4 min |
| **Calibrate** | Voltage, current in each range, and the limit | A better multimeter and a load | As long as the points take |

The calibration is saved in the unit. An update and a factory reset leave it as it is.

### Zero current
Take the device off, turn the output off and press [[full:**ZERO** on the home page for 2 s, or ]]**Zero current** in the app.

### Calibrate current
1. Let the unit run for 20 minutes.
2. Take everything off the posts, also the sense wires.
3. Choose **Calibrate current** in the app and press **Start**.
  => The output goes through its voltages by itself. The app says when it is done.
  !! It stops | Something is connected, or a fault came up. The old values stay.

### Calibrate against a meter
Do this only with a meter you trust more than the unit, 6.5 digits for the figures in <<specs#Accuracy>>.

!caution A wrong point makes every later reading wrong. | Do the <<check::performance check>> first and write its figures down.

1. Warm up unit and meter for 20 minutes.
2. Open **Calibrate** in the app. It leads through the steps in the table.
3. Zero with the output off, then turn the output on.
4. For each step connect the meter as the step says, press **Take point**, type what the meter shows and press **Next point**.
5. Press **Save**.
  => The date of the calibration is new. The output is off.
6. Repeat the performance check.

| Step | Points are taken of |
|---|---|
| **Auto-zero, all ranges** | The zero |
| **Output on, faults clear** | A check only |
| **Voltage set**, **LDO sense**, **Voltage input A**, **Voltage input B** | The voltage the unit makes, and its ways to read it |
| **Current LOW**, **Current MID**, **Current HIGH** | Each range, meter in series with a load |
| **Current limit** | The limit |

The unit has no calibration certificate, and a calibration by hand does not replace one.

@@ care | Care and opening the case | Care | howto
> Cleaning, storage, and what you can reach inside.

### Clean it
%full
1. Switch off, pull the mains plug and take every cable off.
2. Wipe the case with a dry cloth, or one slightly damp with water.
3. Take dust out of the vents with a soft brush.
%end
%solo
1. Take every cable off.
2. Wipe the case with a dry cloth, or one slightly damp with water.
3. Take dust out of the grooves with a soft brush.
%end

!caution No solvents. | Alcohol and cleaners can attack the plastic. Never let liquid in.

### Store and carry it
- Dry, at room temperature, with nothing in the posts.
- Take all plugs off before you carry it. Do not lift it by a cable[[full: or the knob]].
%full
- The clock runs on from its coin cell.
%end

### Service plan
| When | Do |
|---|---|
| Before each precise measurement | Warm up and zero |
%full
| Before each use | Look at the mains cable and the inlet. Damaged: do not use them |
%end
| When dust shows | Clean |
| Once a year, or in doubt | <<check::Performance check>> |
%full
| When the date is wrong after a start | New <<care#Clock cell::clock cell>> |
%end

### Open the case
%full
!warning Mains inside. | Pull the mains plug before you take out the first screw. Do not touch the mains module or the inlet tabs: capacitors stay charged. If you are not qualified for mains work, do not open the case.
%end

%full
![case-full-open](Render of the open case, the top cover lifted off.){w=112}
%end
%solo
![case-standalone-open](Render of the open case, the lid lifted off and the three screws below.){w=112}
%end

%full
1. Switch off, pull the mains plug out of the unit, take every other cable off and wait some minutes.
2. Take out the M3 screws of the top cover: four on the left side, five on the right side, and the two upper ones at the back.
3. Lift the cover straight up.
4. To close, put the cover on from above and fit all screws, finger tight. No wire may be pinched.
5. Plug the mains cable in only when the cover is on.
%end
%solo
1. Take every cable off and wait a minute.
2. Turn the unit over and take out the three M2 screws in the bottom.
3. Turn it back. Loosen the lid all round, it holds with snap ridges, and lift it.
  => The main board lies in the base.
4. To close, press the lid on until it snaps, and fit the three screws, finger tight.
%end

!caution Static electricity. | Touch grounded metal first, and hold boards by their edges.

%full
### Inside the case
![hw-inside](The open case from above, front at the bottom.){w=112}

{co}
| No. | Part | Note |
|---|---|---|
| 1 | **Mains inlet** | Tabs carry mains voltage |
| 2 | **Mains terminal** of the module | Carries mains voltage |
| 3 | **Mains module** | WX-DC2412. Carries mains voltage, stays charged |
| 4 | **24 V output** of the module | To number 5 |
| 5 | **24 V DC terminal** | On the main board |
| 6 | **Main board** | |
| 7 | **Front frame** | Front panel board, display and keys |
%end

### Main board
![hw-board](Main board from above, front at the bottom.){w=150}

{co}
| No. | Part | Note |
|---|---|---|
| 1 | **24 V DC terminal** | [[full:Left minus, right plus, seen from the front]][[solo:Not used in the standalone]] |
| 2 | **Fuses F1, F2** | F1 for 24 V DC, F2 for USB-C |
| 3 | **Debug header** | For developers |
| 4 | **microSD card** | Web app and fonts |
| 5 | **Link connector** | [[full:Cable to the front panel]][[solo:Empty in the standalone]] |
| 6 | **POWER loop** | [[full:Two tabs, leads to the front panel]][[solo:Two tabs, joined with each other]] |
| 7 | **Supply lights** | One for each inner supply: VIN, 12V, 5V3, 5V, 3V3, 1V2 |
| 8 | **Linear stage** | Heatsink under the board. Hot after a high load |
| 9 | **Display connector** | [[full:Flat cable to the front panel]][[solo:Empty in the standalone]] |
| 10 | **Relays** | Output and discharge |
| 11 | **RESET** | Restarts the main processor. The output goes off |

While the unit is on, all six supply lights are lit.[[full: Do not look for them with the mains plug in: use USB-C.]]

### Fuses
%full
**Mains fuse.** It sits in the drawer of the inlet, 5 x 20 mm.
1. Switch off and pull the mains cable out of the unit.
2. Pull the drawer out and look at the fuse.
3. Put in a new one of the same type and value, and push the drawer in.

If it blows again, do not try a third one. The module or the wiring has a fault.

**Main board.** F1 and F2 are 5 A, size 1206, and soldered.
%end
%solo
F1 and F2 are 5 A, size 1206, and soldered.
%end
They do not blow in normal use. A blown one means another part has failed: find it first, then fit the same type, see <<parts>>.

### Memory card
The card holds the web app, fonts and the start picture. Without it the unit measures and answers SCPI, but gives no page.
1. Format a microSD card as FAT32.
2. Copy all files of the release zip to its top folder.
3. Copy `FONTS.BIN` beside them. It is in the folder `firmware/main-h417/sdcard` of the project on GitHub.
4. Open the case as above and push the card in.

%full
### Clock cell
The clock keeps time on a CR2032 coin cell on the front panel board.
1. Open the case as above.
2. Slide the old cell out. Put the new one in the same way round.
3. Close the case and set the time with **Set from PC** in the settings, page **System**.

!warning Keep coin cells away from children. | A swallowed cell can kill.

The same board has a 2-pin header for a case fan, set with **Fan** under SETUP, SYSTEM, and beside it H2 for a temperature sensor, an NTC of 10 kΩ with B 3950. The unit comes without both.
%end

### Firmware
Update in the app: {Help > Check for updates}, or {Instrument > Update firmware...} with a file. Output off, and do not take the power away while it writes. Settings and calibration stay. If the power fails, the next start finishes the update or goes back. [[full:The POWER light is purple while firmware is written, and the keys do nothing. New firmware for the main board or the front panel that does not start is replaced by the old one.]][[solo:New firmware that does not start is replaced by the old one.]] The steps are in the user manual.

### Repair and disposal
Schematics, board files and case files are in the project on GitHub. Not for household waste: take the unit to a collection point for electronics[[full:, the coin cell to one for batteries]].

@@ build | Put the case together | Assembly | howto
%full
> The printed parts, the screws, the mains part and the order. The same steps in reverse take the unit apart.

![case-full-exploded](Render of the parts in the order they go together, with the mains module and the inlet.){w=126}

### Printed parts
| Part | Job |
|---|---|
| **Bottom frame** | Carries the main board and the mains module on four posts each |
| **Front frame** | Holds the display, the front panel board and the key mats |
| **Left rail**, **right rail** | Behind the front frame, take the screws of the top cover |
| **Back cover** | The back, with the cut-out for the mains inlet, 27.4 x 47.2 mm |
| **Top cover** | Top and both sides in one piece |
| **Knob** | Pressed on the encoder |
| **Feet** | Four corner mounts with 10 mm rubber pads |

PETG or similar for the case, ASA for the knob, ABS for the feet.

### Screws, inserts and cables
| Item | Number | Where |
|---|---|---|
| M3 x 6 | 4 | Main board |
| M3 x 6 | 4 | Mains module |
| M3 x 8 | 2 | Mains inlet |
| M3 x 6 | 2 | Front frame, from below |
| M3 x 6 | 4 | Front frame, two on each side |
| M3 x 6 | 2 | Back cover, lower screws |
| M3 x 6 | 11 | Top cover: 4 left, 5 right, 2 at the back |
| M3 x 8 | 4 | Feet. M3 x 10 with shims of 1.6 mm or more |
| M2 x 4 | 4 | Front panel board |
| M3 inserts, M3 x 4, 4.2 mm outside | One for each M3 screw | Printed parts |
| M2 inserts, 3.2 mm outside | One for each M2 screw | Front frame |
| Link cable, 7 pins, 1.0 mm pitch | 1 | 150 mm |
| Flat cable, 20 way, 1.0 mm pitch | 1 | 120 mm, contacts on opposite sides |
| Leads with 4.8 mm tabs | 2 | POWER loop |

### Set the inserts
![hw-insert](An insert going into a printed part, cut open.){w=150}

1. Heat a soldering iron to about 230 °C.
2. Put the insert on its hole and press it in slowly, straight down.
  => It sits flush.
  !! It tilts | Heat it again and straighten it before the plastic cools.

!warning Hot parts. | Iron and inserts burn. Let them cool.

### Put it together
1. Set all inserts.
2. Screw the main board on its four posts in the front of the bottom frame.
3. Lay the key mats, then the front panel board, into the front frame from behind. Fix the board with four M2 x 4.
  => Every key moves freely and comes back.
4. Fit the two rails behind the front frame.
5. Fix the front frame to the bottom frame.
6. Connect the link cable first, pin 1 to pin 1: it carries the ground of the front panel. Then the flat cable, then the two leads of the POWER loop, U1 to U1 and U2 to U2.
7. Press the knob on. It must go in when you push it.
8. Connect a USB-C charger, press **POWER** and look: the display starts and every key answers. Do not touch the boards.
9. Switch off and take the charger away.

### Mains inlet and module
!warning Qualified persons only. | This part carries mains voltage. Only a person qualified to work on mains may do it, and answers for wire, fuse, insulation, earth and the final check by the rules of the country.

![hw-dc](The 24 V DC terminal at the rear left corner of the main board, from above, front at the bottom.){w=108}

1. Screw the module WX-DC2412 on the four posts in the rear of the bottom frame, mains terminal to the back.
2. Put the inlet into the cut-out of the back cover from outside, switch up, socket down. Fix it with two M3 x 8.
3. Fix the back cover to the bottom frame.
4. Wire the inlet through its fuse and switch to the mains terminal of the module. Insulate every tab.
5. Wire the 24 V output of the module to the 24 V DC terminal of the main board. Go by the plus and minus marks on the module. On the main board minus is left and plus is right, seen from the front.
6. Choose the fuse from the data sheets of the module and the inlet.
7. Fix all wires so that none can come loose, touch a heatsink or reach the 24 V side.
8. Fit the top cover with all its screws. Only then plug in for the final check.

!warning Check plus and minus twice. | A swapped 24 V supply can destroy the main board.

### Feet
Fit the feet with four M3 screws from below. If the unit rocks, put shims between foot and case.
%end
%solo
> Three printed parts, three screws. The same steps in reverse take the unit apart.

![case-standalone-exploded](Render of the parts in the order they go together.){w=124}

### Parts of the case
| Part | Number | Job |
|---|---|---|
| **Base** | 1 | Holds the main board on a centring pin |
| **Front plate** | 1 | The front, round the connectors |
| **Lid** | 1 | Closes the case with snap ridges |
| M2 x 20, countersunk | 3 | From below |
| M2 inserts, M2 x 3.2 x 3 | 3 | In the lid, for the three screws |

PETG in black, white and orange, 0.4 mm nozzle, 0.2 mm layers. The supports are set in the file.

### Set the inserts
![hw-insert](An insert going into a printed part, cut open.){w=150}

1. Heat a soldering iron to about 230 °C.
2. Put the insert on its hole and press it in slowly, straight down.
  => It sits flush.
  !! It tilts | Heat it again and straighten it before the plastic cools.

!warning Hot parts. | Iron and inserts burn. Let them cool.

### Put it together
1. Join the two tabs of the POWER loop on the main board with a short lead for 3 A.
2. Put the microSD card in.
3. Lay the main board into the base, on the centring pin.
4. Put the front plate over the connectors at the front.
5. Press the lid on until it snaps all round.
6. Turn the unit over and fit the three screws, finger tight.
7. Connect the charger.
  => The power light is lit.
%end

@@ parts | Parts | Parts | reference
> Parts you may want to replace or order, with maker's number and LCSC number. The full parts lists are in the project files.

%full
### Mains part
| Part | What to look for |
|---|---|
| **Mains module** | WX-DC2412, 24 V DC, 4 A, board 106.5 x 57 mm |
| **Mains inlet** | IEC C14 with 5 x 20 mm fuse drawer and red rocker switch, screw flange, for a cut-out of 27.4 x 47.2 mm |
| **Mains cable** | IEC C13, for your country |

%end
### Connectors
| Part | Maker's number | LCSC |
|---|---|---|
| Output post, red | AMASS 24.245.1 | C7437326 |
| Output post, black | AMASS 24.245.2 | C7437327 |
| Lever terminal, trigger and sense | KEFA KF141R-2.54-2P | C475124 |
| Logic port header | XFCN PZ254R-12-10P | C492433 |
| 24 V DC terminal | MAX MXHB825-8.25-02P | C5188513 |
| USB-B 3.0 | HC-USB3.0-L1845-BF | C7501849 |
| USB-C | TYPE-C30510-511-L680 | C42400650 |
| Ethernet | HanRun HR913550A | C163507 |
| Card holder | HANBO TF-018B-H15 | C2962372 |

### Protection and relays
| Part | Maker's number | LCSC |
|---|---|---|
| Fuse F1, F2, 5 A | CFS12V3T5R0 | C163128 |
| Surge clamp | SMCJ26A | C53260909 |
| Output relay | Omron G5NB-1A4-EL-HA DC12 | C1524671 |
| Discharge relay | Omron G5NB-1A-E DC12 | C225714 |
| Discharge resistor, 2 pieces of 47 Ω | FRP2512F47R0TS | C7468221 |

### Main parts of the main board
| Job | Part | LCSC |
|---|---|---|
| Main processor | WCH CH32H417QEU6 | C49363240 |
| Converter, 16 bit | 3PEAK TPC51701 | C18164416 |
| Set voltage | TI DAC8551 | C524800 |
| Reference, 2.5 V | ADR3425 | C49208999 |
| Current amplifier, 3 pieces | TI INA240A1 | C2060769 |
| Shunt, High | Ohmite LVK12R020 | C3954451 |
| Shunt, Mid | Viking ARG06BTC0020 | C37635715 |
| Shunt, Low | Viking ARG05BTC2000 | C2828690 |
| Range switch, 3 pieces | BLP016N04LC-Q | C49328363 |
| Pre-regulator | TI LMR51450 | C5782413 |
| Linear stage | COS29752WU | C41428569 |

!caution Same type only. | Another shunt, reference or amplifier changes the figures. Calibrate after such a repair.

%full
### Front panel
| Part | Maker's number | LCSC |
|---|---|---|
| Panel processor | WCH CH32V203C8T6 | C3001172 |
| Encoder | ALPS EC11N1525404 | C470748 |
| Key and POWER light, 25 pieces | OPSCO SK6812MINI-EA | C5378731 |
| Display connector | FPC50-T1T1-2000-A | C54333688 |
| Coin cell holder | MY-2032-08-J-FE | C19184094 |
| Coin cell | CR2032 | |
| Buzzer | YS-SBZ8530C05R30 | C7421674 |
%end
