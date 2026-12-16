# Auto-range and firmware rule check, 2026-12-16

**All four range switches are under 15 us with the KP184 load.** None of 4800 LOW/MID switches took over 15 us, the slowest 12.9 us. The whole firmware was checked against your rules and the violations found are fixed, except one delay listed under "Still open". A plain resistor still has to confirm the behaviour near 40 mA.

## 1. Switching times, final build
KP184 steps at 3.3, 5 and 12 V, 40 each, with 12 V done twice. Time from the first sample past the limit to the range pins changed.

| Switch | Typical | Slowest | Over 15 us |
|---|---|---|---|
| LOW to MID | 2.2 us | 5.7 us | 0 of 160 |
| MID to LOW | 5 us | 8.1 us | 0 of 155 |
| HIGH to MID | 5 to 7.5 us | 10 us | 0 of 161 |
| MID to HIGH | 2.6 to 5 us | 5.1 us | 0 of 160 |

- MID to HIGH counts from the moment the load itself passes 40 mA. The KP184 ramps slowly and needs about 20 us to get there.
- The first 12 V run showed 3 switches at about 32 us. The script had started counting on two samples where the amplifier was still settling. Counted from the real crossing they took 5 us. I changed the script, and it now prints those early samples.
- Four load-off steps at 12 V logged no switch, so they have no time.

## 2. MID to HIGH: what was wrong
- **My mistake:** for 2 ms after leaving LOW, I had let MID go up to 58 mA. That made the switch take 42 to 57 us. I logged it as "by design" instead of a fail.
- **Why I had added it:** after LOW, the 47 uF output capacitor recharges through the 2 ohm shunt. That reads as up to 55 mA whatever the load is.
- **First fix, failed:** the normal limit straight away. It met 15 us, but a 30 mA load bounced about 590 times a second.
- **Final fix:** the firmware uses two samples to separate the load from the recharge, and switches as soon as the load itself is over 40 mA. No waiting time.
- Both old "pass" entries in the run log are now FAIL.

## 3. Rule check of all the firmware
| What broke the rule | Before | Now |
|---|---|---|
| Output current and short guard | read every 250 us or 2 ms | every sample, every pass |
| Sample stream | started by hand | starts with the LDO, so the guard, overvoltage check and range always have live data |
| Pump voltage | every 10 ms, fault after 25 ms | back to back, fault after 2 ms |
| 24 V input on the MCU's own ADC | every 10 ms | back to back, fault after 2 ms |
| Front panel bytes | 4 ms batches | used as they land |
| Display values | 10 ms wait, 10 fps | no wait, 30 fps |
| Display range | showed the comparators' range | shows the range in force |
| Display current | whole mA | uA |
| Time checks | could jump when an interrupt landed between two clock reads | safe helper in 14 files |

- Every other delay has its physical reason written beside it, except one (see "Still open").
- No blocking waits and no bit-banging found in the production code.

## 4. Crashes and freezes fixed
- **Crash:** branch prediction on the V5F core corrupts a register. On: 40 of 41 runs reset. Off: 0 of 57. It is off.
- **Freeze:** a hardware divide that overlaps an interrupt stops the V5F. The firmware no longer uses hardware divides. Cause unknown.
- **Range stuck in HIGH** after a 1 A step. Fixed.
- **Late interrupts:** the Ethernet link check ran from slow flash on every pass. Now in RAM.
- **Late switches, up to 97.6 us:** a setpoint write paused sampling at the wrong moment. Fixed.
- **False overvoltage trip** when the sample stream stops. Fixed.
- **HIGH range calibration** ran off its table above 5.5 V. Fixed.

## 5. Tests on the final build
| Test | Result |
|---|---|
| Boot | 25 of 25 checks |
| Range switches, 2400 each way | 0 over 15 us, no lost samples |
| Crash rounds | 15, clean |
| Quick stops and starts | 600, clean |
| Voltage ramps, 170 s | 2768 rounds, no freeze |
| Switch-on with the charge pump off | refused, 4 of 4 |
| Keithley, 5 V set | 5.0148 V at no load, 5.0042 V with the KP184 set to 1 A |
| Host tests and network test on the PC | pass |

Run on the build just before it, same protection code except the pump fault delay:

| Test | Result |
|---|---|
| 1 A load on a 100 mA limit | short guard trips |
| Ramps to 10 V at a 20 mA limit | 6, no false trip |
| Pump voltage in ramps and range changes | at least 9 V above the output |

## 6. Still open
- **Resistor test near 40 mA.** Set to 35 to 50 mA, the KP184 pulses and the range follows, hundreds of changes a second. With the range fixed it holds steady, so the range change sets it off. A resistor shows whether the board or the KP184 is at fault. It also gives the fast load edge the KP184 can't.
- **30 mA steps** make 2 to 3 switches up instead of one. The build before did the same. Same resistor test.
- **LOW range noise:** 0.69 uA at 5 V against the 0.45 limit. Waiting for the scope.
- **PSU_OK delay:** 5 ms, with no physical reason found yet. The 24 V check already trips in 2 ms.
- **Low pump voltage:** the refusal under 7 V was not reached, the pump recovers too fast. Refusal with the pump off works.
- **Display changes:** not checked on the screen.
- **Old lock-up:** one on an earlier build, cause unknown, not seen since.

Details: `docs/bringup/HW26-run-log.md`, rows 26.34 to 26.60.
