# Logic port and trigger: what was not clear, and what it is now

Branch `logic-clear`, 2026-12-29. Demo unit only (`?demo&fw=full&e2e`), nothing tried on the real unit.
Pictures before: `D:/pio-build/tmp/logicui/before/`. After: `D:/pio-build/tmp/logicui/new/`.

## 1. Used as someone who has never seen it

| Where | What was wrong | Kind | Now |
|---|---|---|---|
| Lines | The traces had 280 of 960 px, the controls the rest (`before/lines-uart.png`) | Wrong size | Traces 460 px, controls in one narrow row for each line |
| Lines | A flat line gave no clue whether it was high or low | Not clear | The time a line is high is filled |
| Lines | With a bus read, the other six lines said "Not sampled" although the unit reads their levels | No effect | Drawn in blue from those readings |
| Lines, Decode | Pointing at a line did nothing: no level, no width. No zoom, no pan | Missing | Level, width, period, frequency to one sample. Wheel, drag, double-click as in the plot |
| Lines, Decode | The plot and the lines did not show each other's time | Not clear | One pointer, drawn in both |
| Decode | Closer than one sample a column the lines broke into dashes (`before` build, SPI zoomed in) | Fault | Whole lines |
| Lines, Decode | **Protocol** and **Listen** were two choices for one thing, in other places in each view | Doubled | One bus choice and one button, **Read UART**, the same in both |
| Decode | **Listen** needed **Port** first, and that switch was only in Lines | Wrong place | **Read** turns the port on |
| Decode | **Speed** for I2C and SPI changed nothing that was decoded | No effect | Gone. The clock as read stands there, and the limit |
| Decode | Pins of another bus could be chosen and were then never sampled | No effect | The unit samples the lines that belong to the pins. Said when they cannot be sampled together |
| Decode | Further out the bytes were orange slivers without a word | Not clear | The text stands beside its mark, as in the plot |
| Decode | The list had one row for each byte: "w", "a", "k", "e" | Not clear | **Messages**: time, text and hex. **Bytes** has the old list |
| Decode | Errors were only found by scrolling | Not clear | **Errors 6**, red. Pressed: only those |
| Decode | Nothing said where the wires go | Missing | The socket, pin 1 to 10, and each wire, before anything is read |
| All | No supply on VCC_EXT looked like a silent device | Not clear | "Nothing changes on D6, D7. Check VCC_EXT, GND and the wires." |
| Left tab **Port** | Called like the logic port, but it is the trigger socket | Wrong name | **In/Out** |
| Trigger | "Port" as a source, "Turn on Listen in Logic" as the help | Not clear | **Trigger in**, and a button **Read D7** |
| Trigger | Dock tab: no word on what is armed or what fired | Missing | A card: "D7 rises. Last 08:06:47, D7 rise. 12 captures." |
| Trigger out | Seven switches of which one could be on, **Send pulse** below the edge of the pane | Not clear | One list, a picture of the pulse with delay, width and 3.3 V, the button in sight |
| Trigger in | Nothing said what the app does late and what the unit does at once | Not clear | Two headings |
| Pulse on D0 to D7 | A 1 ms pulse left no trace | Missing | An orange mark with its length, at the time it was asked for |

## 2. The questions, and where the answer is

| Question | Answer on screen |
|---|---|
| Which pin is which | Names in the fields of Lines, the socket in the empty view |
| High or low now, and at the pointer | Dot and word on each line, tag at the pointer |
| How do I start | **Read UART** |
| Which bus, which speed | The button, the speed under it |
| What do the bytes say, and when | Under their signal, and in **Messages** |
| How do I find an error | **Errors** |
| Set a pin | **Output**, then **High**, **Low**, **Pulse** |
| Start or stop a recording from an edge | **In/Out**, **In**, **Recording** |
| Give a pulse out | **In/Out**, **Out** |
| What is armed, what fired last | The card in **Trigger** |

## 3. Needs firmware

- The supply on VCC_EXT cannot be measured. The app can only say that nothing moves.
- Two buses, or all eight lines, in the stream at once. The unit samples one group.
- When a pulse on D0 to D7 really left: the unit does not say. The mark stands where the app asked for it.
- Pulses out that the unit sends by itself (limit, step, fault) are not counted by the unit. The app counts its own.
- Recording from a pulse is started by the app, some ms late. The unit has the exact time.

## 4. Not checked

- Nothing on the real unit, no wires. Pin 1 to 10 of the socket comes from the netlist of 12-13 (H2, U25), not from the board in hand.
- 3.3 V out, and 3.3 V and 5 V in, come from the design note of the trigger port, not from a measurement.
