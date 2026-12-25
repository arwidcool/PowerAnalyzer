# Build spec: screens 55 to 66 and the greyed controls of the older screens

Owner 2026-12-22: all mockups approved. "Make sure we're using the latest version of the mockups, and then integrate
all the features from the other mockups that we haven't yet."

The approved screens are the spec, one for one: `SMU/mockups/pc-app/board/<name>.html` (never edit or retake them).
Pictures: `D:/pio-build/PowerAnalyzer-app/shots/<name>.png` for 55 to 66. Where two screens show the same part, the
highest number wins: the instrument bar is the one in 62, not 24 or 57. The dashed blue outline and the "New" tag are
mockup marks, not part of the design. Mockup source: `SMU/mockups/pc-app/otii/ideas3.js` (55 to 61), `volt.js` (62 to 66).

## Rules for everyone
- No git, no flash, no board, no serial port, no unit address. Demo unit only.
- Never fake a value. A control whose command the unit does not know stays greyed with "Update the firmware."
- Fix causes, never hide an error. Text short, concise, direct (concise-text skill). No emojis.
- No recursive search on G:. Output of long runs is never piped into tail, head or sort. No visible windows.
- Quick commands 10 to 30 s timeouts. Temp and build output on D:. Stop every server you start, by PID.
- Small, exact edits in shared files (App.tsx, coreCommands.ts, app.css): another agent edits them too. Re-read the
  lines right before each edit. New work goes into new files where possible.
- Pure maths goes in its own file with tests in `ui/tests`.
- Compare each finished screen with its mockup at the same size, side by side, and look at both pictures.

## Package A: voltage, battery, limits
| Item | What |
|---|---|
| 62 | Instrument bar: one Voltage block, one Current block, reading, set button, scale. 0 to 15 V, current log 1 uA to 3 A with the peak mark. The handle drags. Dragging only proposes: a release opens Set / Cancel as in 64. A device limit, when typed, is drawn on the scale |
| 63 | Set window: Fixed, Battery, Sequence. Type, plus and minus, step 1 mV to 1 V, slider, named saved voltages (add, rename, remove), Now and new value, Cancel, Set. Enter sets, Esc closes. The current limit button opens the same window for the limit |
| 64 | Drag the voltage line on the live plot. The track shows 0 to 15 V while dragging. Nothing is sent before Set |
| 65 | Battery: the nine types, cells in series, capacity, charge, resistance, cut-off, drain speed, when empty, import a curve (CSV: charge %, volts), save a battery. Resistance is per cell. Refuse a pack over 15 V. Curves: typical per type from cited public sources, source noted in the code; the window says "Typical curve" |
| 66 | Battery running: bar and Readings panel. All values come from `SOUR:BATT?` |
| 57 | Output on is blocked while the set voltage or limit is above the device limits. "Use safe values" sets the limits, never higher than what is set now |
| Fault 1 | The Console and any other path go through one limit check, in all SCPI spellings (long, short, SOURce:, MIN/MAX/DEF, mV/mA suffix, several commands on one line) |
| Fault 2 | Picking a device while the settings are above its limits shows the 57 card at once; with the output on it offers "Output off" and "Use safe values" |
| 04 | Sequence: Run, Sine, Square and From capture |
| Older screens | Settings, left panel, Instrument menu, calibrate dialog: wire each greyed control that has a command below |
| Demo | `link/demo.ts` answers every command below, with a real battery model, so all of it can be tried without a unit |

## Package B: review screens
| Item | What |
|---|---|
| 55 | Under 1500 px wide or 850 px high: left panel to its rail, dock to its strip, on first start only. The user's own layout always wins. All three tracks visible at 1366x768 |
| 56 | Left panel sections fold to one line with a live summary; state kept. Logic pins fold by default while there is no data |
| 58 | Selection toolbar: length, mean, peak, charge; Save, Zoom, Use as Active, Use as Sleep, Find similar. Edges drag, also on saved selections. It never covers its selection |
| 59 | Pulses tab: find pulses above a level, group by shape, count, period, length, peak, charge each, share, rest between; marks on the plot; Previous, Next, Overlay, Copy; names can be edited. From every row's min and max, exact charge from the row sums. Works on live hold and recordings |
| 60 | Where the charge goes, and what if (period per pulse type, sleep current) into the battery life maths already in `selmath.ts` |
| 61 | Checks tab: add, edit, remove checks (peak, mean, sleep, charge per pulse, total charge, min voltage), limit line on the plot, pass or fail, Go to fail, export report (HTML), saved with the project. Lost samples in the span give "Unknown", never Pass |
| Fault 3 | Automatic trigger captures never enter the undo list |
| Fault 4 | Same as 55 |
| Memory | Closed recordings in the undo list: bounded by bytes, not only by count |
| Lost samples | A selection with lost samples is marked in the table, with the count |
| Notes | A note stays with its recording after a rename |
| 53, 45, 40 | Track heights also in review; Tracks lists Range; selections kept between starts; bands in the PNG export |

## Commands (firmware package C, demo in package A)
Units V, A, s, Ohm, Ah. Every setter has a query. Out of range: -222. A command that does not fit the state: -221 with the reason.

| Command | Meaning |
|---|---|
| `SYST:CAP?` | Comma list of the groups this firmware has: `BATT,SEQ,RELAY,PROT,ARANGE,CV,CAL,PANEL,CLOCK,CARD,LAN,TRIG,LOGIC`. Old firmware answers -113: the app greys them all |
| `SOUR:BATT:CURV <21 values>` | Pack no-load voltage at 0, 5 ... 100 % charge, rising |
| `SOUR:BATT:CAP <Ah>`, `:SOC <%>`, `:RES <Ohm>`, `:CUT <V>` | Pack values. SOC also while it runs |
| `SOUR:BATT:SPE 1\|10\|100`, `:EMPT OFF\|HOLD` | Drain speed; when empty |
| `SOUR:BATT:STAT ON\|OFF\|PAUS` | Start, stop, pause (voltage held, no charge counted) |
| `SOUR:BATT?` | state (0 off, 1 runs, 2 paused, 3 empty), SOC %, Ah used, no-load V, set V now, largest drop V since the last query |
| `SOUR:SEQ:CLE`, `:ADD <shape>,<V>,<A>,<ramp s>,<hold s>,<stop A or 0>`, `:REP <n>`, `:STAT ON\|OFF`, `SOUR:SEQ?` | Shapes STEP, RAMP, HOLD, SIN, SQU. Query: state, step, repeat, seconds |
| `OUTP:REL AUTO\|OPEN\|CLOS`, `OUTP:DISC:AUTO`, `OUTP:DISC:TIME` | Relays |
| `CURR:PROT`, `CURR:PROT:DEL`, `OUTP:PROT:SHOR`, `POW:LIM`, `VOLT:MAX`, `CURR:MAX` | Protection and ceilings |
| `CURR:RANG:MODE SOFT\|HARD`, `:LOW`, `:MID`, `:TIME?` | Auto-range (SENSe) |
| `OUTP:MODE?` | CV, CC or OFF |
| `CAL:STAT?`, `CAL:POIN`, `CAL:SAVE`, `CAL:ABOR` | Calibrate dialog, screen 07 |
| `SYST:PAN:BRIG`, `SYST:PAN:STAR` | Front panel |
| `SYST:TIME`, `SYST:DATE` | Clock |
| `MMEM:CARD?`, `MMEM:LOG`, `MMEM:LOG:INT` | Card |
| `SYST:COMM:LAN:DHCP`, `:ADDR`, `:MASK`, `:LINK?` | Network |
| `TRIG:PORT OFF\|IN\|OUT`, `:EDGE`, `:PULS <delay>,<width>` | SMA port |
| `DIG:LEV?`, `DIG:STAT?`, `DIG:ENAB` | Logic port |

A group the hardware or an existing driver cannot serve is left out of `SYST:CAP?` and named in the report with the reason.
