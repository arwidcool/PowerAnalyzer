# Package C: firmware commands (BUILD-55-66.md)

Code and PC tests only. Nothing flashed, no board used, nothing committed, the real firmware folder not written.
Patch: `D:/pio-build/agent-fwcmd/fwcmd.patch` (35 files changed, 10 new). Base: copy of 2026-12-22 00:44 with the uncommitted changes.
Labels: [V] tested here on the PC, [I] from reading the code, [HW] needs the board.

## Changed or limited commands, first

| Command | What differs from the spec |
|---|---|
| `DIG:LEV?` | Always -221 "not measured on this board". VCC_EXT goes only to the clamp and the level shifter, to no ADC input (netlist). `DIG:STAT?` and `DIG:ENAB` work, so LOGIC stays listed |
| `MMEM:CARD?`, `MMEM:LOG`, `MMEM:LOG:INT` | Left out, -113. `CARD` is not in `SYST:CAP?`. The card driver reaches only the root and the update folder, has no free space query, and appends only to the file it made last, shared with the web update |
| `SYST:PAN:STAR GRAPH` | -221 "no graph screen yet". `HOME` works |
| `TRIG:PORT OUT` | Sets the direction and stays `OUT`. Each `*TRG` sends one pulse with `TRIG:PULS <delay>,<width>`. The app has no button for it yet. Width 3 us to 0.1 s, delay 0 to 0.1 s |
| `CAL:POIN <item>,<n>[,<meter value>]` | Lines have 2 points and the current limit 5, as the driver has them, not 10 as in the mockup. Without a value: takes the reading. With one: stores it |
| `SOUR:BATT:CURV`, `:CAP`, `:RES`, `:CUT` | Refused while the battery is on (-221 "battery on"). `:SOC`, `:SPE` and `:EMPT` can change |
| `SOUR:BATT:RES` | 0 to 200 Ohm. The demo unit takes 1000 |
| `CURR:RANG:LOW`, `:MID` | 0.0002 to 0.00045 A in steps of 10 uA, 0.02 to 0.05 A |

Queries that are refused put the reason in the error queue and send no answer line, as every query already did.

## Commands

All: name, format, limits and refusals tested over TCP against a model of the unit [V]. "Driver" is what the real one calls.

| Command | State | Driver |
|---|---|---|
| `SYST:CAP?` | `BATT,SEQ,RELAY,PROT,ARANGE,CV,CAL,PANEL,CLOCK,LAN,TRIG,LOGIC` | |
| `SOUR:BATT...` | New | `SourceMode`, `BattLogic` |
| `SOUR:SEQ...` | New. Extra: `ADD? <n>` returns step n | `SourceMode`, `SeqLogic` |
| `OUTP:REL AUTO\|OPEN\|CLOS` | OPEN: output off, `OUTP ON` refused. CLOS: only with the output on, back to AUTO when it goes off | `OutputSeq` |
| `OUTP:DISC:AUTO`, `:TIME` | AUTO is saved. TIME 1 to 10 s, the longest pulse, not saved | `Relay`, `Settings` |
| `CURR:PROT`, `:DEL` | 0.001 to 3.3 A, 3.3 = off (default). 0 to 1 s, default 5 ms. Same trip as the short guard | `Protect` |
| `OUTP:PROT:SHOR` | Short guard, on at start and after `*RST` | `Protect` |
| `POW:LIM` | 1 to 5 W, default 5 | `Protect` |
| `VOLT:MAX`, `CURR:MAX` | Ceilings for SCPI, console, battery and sequence. Not saved, kept over `*RST`. Refused under the present setting | `OutputSeq` |
| `CURR:RANG:MODE`, `:LOW`, `:MID`, `:TIME?` | LOW and MID are saved. TIME: longest switch up since power-up, 0 = none | `RangeCmp` |
| `OUTP:MODE?` | `CV`, `CC`, `OFF` | `Sense` |
| `CAL:STAT?`, `:POIN`, `:SAVE`, `:ABOR` | Below | `Cal` |
| `SYST:PAN:BRIG` | 0 to 100 | `PanelLink` |
| `SYST:TIME h,m,s`, `SYST:DATE y,m,d` | -221 without the panel, it keeps the time. Date first on a clock never set | `PanelLink` |
| `SYST:COMM:LAN:DHCP`, `:ADDR`, `:MASK`, `:LINK?` | Saved, used 0.5 s later. ADDR turns DHCP off. MASK with DHCP on: refused. LINK `100,FULL`, `10,HALF`, `0,DOWN` | `Eth`, `Settings` |
| `TRIG:PORT`, `:EDGE RISE\|FALL`, `:PULS` | Starts the sample stream, its timebase | `Logic` |
| `DIG:STAT?`, `DIG:ENAB` | 0 to 255. -221 "logic port off" when off | `Logic` |

| Answer | Example and fields |
|---|---|
| `SOUR:BATT?` | `1,79.998000,0.000040,3.970000,3.966500,0.003500`: state, SOC %, Ah used, no-load V, set V, largest drop V since the last query |
| `SOUR:BATT:STAT?` | `OFF`, `ON`, `PAUS`. Empty shows only in `SOUR:BATT?` |
| `SOUR:SEQ?` | `1,3,2,4.2150`: state (0 off, 1 runs, 2 waits for the output), step from 1, repeat from 1, seconds |
| `CAL:STAT?` | `2,LDO,1,2.999870,0,20261216,41`: state (0 idle, 1 reads, 2 waits for the meter, 3 one point in), item, point, reading, unsaved, date, zero points |

Calibration items: `VSET, LDO, ADS0, ADS1, LOW, MID, HIGH, ISET`. VSET point 2 puts out 14 V: refused if a ceiling or the over-voltage limit is under it.

## How the two modes work

- They only move the set voltage. Ramp limit, current limit, over-voltage, short guard and power limit are the same code as for a fixed voltage.
- Output off, by hand or by any protection, ends both. So does a voltage set from anywhere else. A protection clears the mode with interrupts off, before it returns, so the ramp interrupt cannot raise the output again [I].
- Started with the output off they wait for `OUTP ON`. A battery comes up at its own voltage. A sequence comes up at `VOLT` first. Both need `CURR` set.
- Stopped by hand (`STAT OFF`) the output stays on where it was. The end of a sequence, its stop current, and an empty battery with `EMPT OFF` turn it off.
- `VOLT` is refused in both, `CURR` only in a sequence.
- Remote sense and the small voltage correction do not act in either mode: the voltage is the calibrated DAC's.
- No samples for 100 ms: the mode ends, the voltage stays, the reason goes to the console. Charge is never guessed.
- There is no link loss rule in this firmware: a lost connection changes nothing, in either mode or in fixed mode.
- `SIN` and `SQU` swing between the voltage before the step and V. Ramp is the period (1 ms or more), hold the total time.
- A rise faster than 1 V/ms is held to 1 V/ms, less with a small current limit.

## Battery loop

Set voltage = curve at the charge left, minus R x current, from 0 to the lowest of `VOLT:MAX`, the over-voltage limit and 15 V.

**Why it needs a limit.** A capacitor at the load turns every voltage change into current, and the resistance turns that back into voltage. Without a filter, 5 Ohm with 4700 uF oscillates by 448 mV [V].

**Limit chosen.** One low-pass on the current of the resistance term: tau = R x 4750 uF / 2, at least 2 ms. The charge count is not filtered.

| R | tau | Gain margin, phase margin (2 ms delay) | (3 ms delay) |
|---|---|---|---|
| 0.2 Ohm | 2.0 ms | x3.6, 180 deg | x2.9, 180 deg |
| 2 Ohm | 4.8 ms | x3.1, 117 deg | x2.2, 109 deg |
| 20 Ohm | 47.5 ms | x2.5, 65 deg | x1.8, 54 deg |
| 200 Ohm | 475 ms | x2.5, 61 deg | x1.8, 51 deg |

- Over about 12000 uF at the load it can oscillate at 20 Ohm and up. Smaller R takes more: 23840 uF at 1 Ohm.
- 528 simulated load steps settle [V]: 0.02 to 200 Ohm, 0 to 4700 uF, resistor, constant current and constant power loads. Largest movement at rest 2.87 mV.

**How quick it is** (63 % of the drop after a load step, simulated):

| R | Time |
|---|---|
| 0.1 Ohm and less | 12.6 ms |
| 0.5 Ohm | 12.8 to 14.1 ms |
| 2 Ohm | 16 to 24 ms |
| 10 Ohm | 35 to 81 ms |
| 200 Ohm | 0.5 to 1.4 s |

The output path alone takes 8.3 ms. **A load pulse shorter than about 10 ms shows only part of its drop.** A real battery drops at once. The pulse's charge is counted in full.

## Memory

| Region | Before | After |
|---|---|---|
| V5F code RAM (limit 92 %) | 99408 B, 75.8 % | 105628 B, 80.6 % |
| V5F data RAM | 229020 B, 87.6 % | 236760 B, 90.6 %, 24616 B free |
| V5F flash image (limit 92 %) | 206760 B, 78.9 % | 226400 B, 86.4 % |
| V3F, all regions | | unchanged |

Largest parts: 256 sequence steps 6 KB, command table +2.4 KB. `CFG_SCPI_LINE` 256 to 384 for the 21 value curve. `DATA/MEMORY_MAP.md` updated.

## Tests

| Test | Result |
|---|---|
| Build, both cores | PASS, no warnings. `fw_rules` clean, `size_budget` PASS |
| `test/host_tests.bat` | PASS, 0 warnings, 3 new tests in it |
| `batt_test` (new) | PASS. Charge right to 0.00001 % of the pack, 0.0001 to 1000 Ah, speeds 1, 10, 100 |
| `seq_test` (new) | PASS. 33 million ticks exact. Sine at most 9.8 mV off at a 15 V swing |
| `mode_test` (new) | PASS. The real `SourceMode` and `OutputSeq` on a modelled board: trips, output off, ceilings, lost samples. 3 A for 4 s: 3331.5 uAh flowed, 3330 counted |
| `test/net/run.sh` | All command checks PASS. Stream checks: see the note |
| PyVISA and HiSLIP part of it | SKIPPED: PyVISA is not installed in this WSL. Also skipped for the base |

Note: of 5 full network runs of the final code, 3 passed and 2 failed, each on one 800 kSPS stream check with 10000 to 12000 samples lost. Both ran beside other jobs on the PC. The model runs in real time with a 20 ms buffer. That check repeated, base and this patch in turn:

| Runs that lost samples | Base | Patch |
|---|---|---|
| PC idle | 0 of 12 | 0 of 12 |
| All cores busy | 2 of 18 | 5 of 18 |

The base loses samples too, so PC load is enough to cause it. The busy counts are too few to rule out a small extra cost from the patch. The stream check on the board settles it [HW].

`mode_test` models `Setpoints`, `Protect`, `Acq` and `Relay`. The real `Setpoints` additions and the over-current trip are built and read, not run.

## Found on the way, not changed

`MEAS:CURR?` cannot read over 2.147 A [I]: `CapModel::currentNa` ends at 32 bits of nA, while the output gives 3 A. The capacitor model uses the same value. Battery and stop current use a new 64-bit version. `MEAS` needs its own fix.

## Needs the board [HW]

5 minutes at most each. Check `SYST:FAUL?` is 0 first. Keithley for volts, KP184 or the 100 kOhm pot as load.

| Check | How |
|---|---|
| Fixed mode unchanged | Both sweep tests before and after flashing |
| Main loop and ramp interrupt load | `Setpoints`, `SourceMode` and `Acq` lap times, sequence running, stream on: no lost samples |
| Battery follows | Flat 4 V curve, 0.5 Ohm, KP184 0 to 1 A: 3.5 V, 63 % in about 13 ms on the scope |
| Loop stays still | 5 Ohm and 20 Ohm, 4700 uF at the output, 100 mA steps: no oscillation |
| Charge count | 1 A for 60 s: 16.67 mAh. Again at 2.5 A |
| Protection ends the battery | Lower `VOLT:PROT` under OUT+: trips, output off, stays off, `SOUR:BATT?` state 0 |
| Protection ends a sequence | Same during a 5 s ramp |
| Short in battery mode | 3.7 V, 0.1 A limit, short the output: guard trips as in fixed mode |
| Sequence | 1 V 1 s, ramp to 5 V in 2 s, 1 V: Keithley and scope, output off at the end |
| Stop current | Step with 0.1 A stop, load 0.2 A: off within a few ms |
| `CURR:PROT` | 0.2 A, 20 ms, load 0.3 A: trips after about 20 ms. Charging a load capacitor counts too |
| `POW:LIM`, `VOLT:MAX`, `CURR:MAX` | 2 W under a heavy load: limit acts. A value over a ceiling: -222 |
| Relays | OPEN, CLOS, AUTO with the meter at the output |
| `OUTP:MODE?` | CV without load, CC at the limit |
| `CURR:RANG:TIME?` | KP184 steps over 0.4 mA and 40 mA: compare with `range time` |
| Calibration | One LDO line, then `CAL:ABOR`: old values back. Save only when wanted |
| Clock, panel, LAN | Set time and brightness, power cycle, read back. ADDR and MASK, reconnect |
| Trigger | OUT, 1 ms delay, 100 us, `*TRG`: scope at the SMA. IN: count edges |

## Apply

1. In `PowerAnalyzer/`: `git -c core.autocrlf=false apply --check D:/pio-build/agent-fwcmd/fwcmd.patch`
2. The same without `--check`. The setting keeps the line endings as they are.
3. Build: `cd firmware/main-h417 && pio run -e main_v3f`, then `test/host_tests.bat`.
4. Flash both images only with the owner's OK: `bash tools/flash_run.sh build`.

Checked 12-22 01:33: applies to the base and to the real folder's files of that time, and gives the work copy byte for byte. No file in the patch had changed in the real folder.

STATUS: DONE
