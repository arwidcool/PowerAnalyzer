# Auto-range report, 2026-12-16

**Auto-ranging works.** None of 4800 LOW/MID switches took over 15 us, the slowest 7.4 us. One case is slower: a load that jumps from sleep straight past 40 mA.

## Switching times with the KP184 load
Sample past the limit to the range pins changed. Steps at 3.3, 5 and 12 V, 40 each.

| Switch | Typical | Slowest | Over 15 us |
|---|---|---|---|
| LOW to MID | 2.2 us | 3.7 us | 0 of 120 |
| MID to LOW | 5 to 7.4 us | 8.3 us | 0 of 117 |
| HIGH to MID | 7 to 8.2 us | 9.5 us | 0 of 119 |
| MID to HIGH, just out of LOW | 42 to 55 us | 57 us | 119 of 119 |

- The last row: for 2 ms after leaving LOW, MID goes up to 58 mA instead of 40. The KP184 also ramps slowly.
- Five steps left no log line. The next step shows the range had moved.

## Crash tests on the final build
- 15 crash rounds, 600 quick stops and starts, 1015 voltage ramps in 170 s: clean.
- 4800 switches in 11 minutes: no fault, no lost samples.

## Range limits
- LOW up to 400 uA, MID up to 40 mA. Settable 200-450 uA and 20-50 mA, saved.

## Fixed
- **Crash:** branch prediction on the V5F core corrupts a register. On: 40 of 41 runs reset. Off: 0 of 57. It is now off.
- **Freeze:** a hardware divide overlapping an interrupt stops the V5F. The firmware no longer uses hardware divides. Cause unknown.
- **Range stuck in HIGH** after a 1 A step, even at 0 mA. After the fix, 120 of 120 steps came back.
- **Late interrupts:** the Ethernet link check ran from slow flash on every pass. Now in RAM. Likely the cause of the last switches over 15 us.
- **Late switches (up to 97.6 us):** a setpoint write paused sampling at the wrong moment.
- **Wrong ages:** an interrupt between two clock reads made a time look huge. Fixed in 8 files.
- False overvoltage trip when the ADC stream stops.
- HIGH range calibration ran off its table above 5.5 V.

## Still open
- Resistor test near 40 mA, to show the range bouncing there comes from the KP184.
- Refusing to switch on with a low charge pump: not tested.
- One lock-up on an earlier build. Not seen again, cause unknown.
- LOW range noise, waiting for the scope.
