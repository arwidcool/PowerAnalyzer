# F20: firmware holds LOW for a settled load

Written 12-16. Built for both cores, host tests PASS, not flashed. [M] BetterSPICE, [I] calculated, [HW] bench check open.
Replaces board changes HW-1, HW-3 and HW-4 (owner, 12-16: the current sensing is not rewired).

## What it does

- The comparators pick the range as before. A fast load step never waits for the firmware to notice it in LOW.
- The load is settled and small: the firmware holds LOW, about 100 times finer than MID.
- The load moves past the limit, or the voltage setpoint moves: the comparators decide again at once.

## The limit

The comparators leave LOW at 0.45 mA at 1.4 V and 0.175 mA at 15 V, because the amplifier offset moves with the voltage.
The hold uses real load current instead: the reading minus the zero-load table at the measured `OUT+`.

| Rule | Value |
|---|---|
| Limit | 0.40 mA of load current |
| Total through the 200 R, load plus zero-load current | 0.45 mA, 90 mV |
| To engage | 8 readings in a row (16 ms) under 85 % of the limit and within 40 uA, setpoint still |
| First 15 ms of a hold | 0.575 mA raw, while the output settles |
| Rest after a release | 50 ms. Doubles up to 2 s when the load ends a hold within 1 s |

Limit by voltage with the modelled zero-load current [M]: 0.40 mA at 1.4 to 5 V, 0.39 mA at 10 V, 0.36 mA at 15 V.

## Release speed

`Acq` checks the newest LOW samples in the TIM10 interrupt, every 4 sample periods (5 us at 800 kSPS).
One sample over the limit gives the range back to the comparators. Expected 5 to 10 us [I], [HW].
It also releases when the samples stop, when `MID_CMP` falls, and when the pump, the LDO or auto range goes off.

## Model, 3.3 V, dip of `OUT+` [M]

| Load step | Comparators only | Held, released after 5 / 10 / 20 us |
|---|---|---|
| 0.34 to 1 mA | 0 mV | 12 / 12 / 12 mV |
| 0.34 to 10 mA | 3 mV | 3 / 4 / 7 mV |
| 0.34 to 100 mA | 26 mV | 16 / 26 / 47 mV |

Comparators only starts at 0.30 mA, already in MID. Entering LOW at 0.34 mA dips 4 mV.
<!--MORE-->

## Needs

- The zero-load tables of LOW and MID: `cal step zl low` and `cal step zl mid` (S14). Without them the hold stays off.
- The sample stream running (`acq start`).

`range extend` shows the state and the limit at the present voltage. `range extend 0` turns it off.

## Bench checks, after S14

1. 100 k pot, 0.1 to 0.5 mA and back, at 1.4, 5 and 15 V: LOW up to the limit, then MID, no flipping.
2. 0.3 to 10 mA and 100 mA steps at 3.3 V, scope on `OUT+`: compare with the table.
3. Scope on `MCU_OVERWRITE_MOS` and the load current: release under 10 us.
4. `acq stats`: no lost frames while held.
