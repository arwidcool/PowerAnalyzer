# Firmware fixes from S10 and S11

2026-12-15. Built for both cores, host tests PASS. **Not flashed**: the unit is disconnected (owner). Nothing here is [V] on the bench yet.

| # | Finding | Fix | Proof so far |
|---|---|---|---|
| 1 | 11.1: the short guard trips while charging a big DUT capacitor | The setpoint ramp starts at 1/8 rate and speeds up while the current stays low. Near the limit the setpoint stays at most 400 mV over the measured OUT+ and the current loop charges the capacitor. The guard waits while OUT+ goes 4 mV over its highest at least every 40 ms; a short cannot keep doing that | [M] host test: 120 of 120 capacitor cases (0-4700 uF, 20 mA-3 A) reach 15 V with no trip. At a 20 mA limit all 108 short cases trip, in 41-43 ms, also with slow current ripple. At 100 mA no trip is due: the current holds at 70 mA. Full board model, as built: 100 uF and 1000 uF at 20 mA, 4700 uF at 20 and 100 mA rise steadily with no trip (runs end at 100-150 ms, before 15 V) |
| 2 | 11.1c: `vout 0` into a charged capacitor trips OVP | With K1 closed and the source giving 5 mA or less, the OVP window follows OUT+ down instead of falling 50 mV/ms. It never follows a rise. The 16 V limit is unchanged. Remote sense waits instead of reporting a lead fault | host test |
| 3 | 11.5a: self-test refuses `en cos 1` with charge on the posts | With K1 open the limit allows up to 100 mV across the cal switch, at most 1/4 of SENSE+, so a dead buffer always fails. With K1 closed nothing changed | host test with the 11.5a numbers |
| 4 | 10.7: setpoint steps take 3 ms | VSET shaping in MID and HIGH, rising setpoints. It tracks the code really sent, so clipping at 0 or full scale does not upset it | [M]: 100 mV step, 63 % in 0.58 ms with the ramp, 2.8 ms as built |


The first ramp version (commits bda9d36, f259054, afc71fb) has a fault: 1000 uF at a 20 mA limit stalls at about 0.6 V
[M, full board model]. Do not flash those commits. The commit after them has the reworked ramp.

Known limit, board as built: in a short at a 20 mA limit the foldback gives about 72 mA. If that current pulses at 40 kHz
[M, not seen on the bench], the 250 us readings can miss it and the guard does not trip. 0.36 W in the LDO, no part at risk.
The foldback diode in the hardware list removes the cause.

## Found on the way

- The cal switch joins `OUT+` straight to `SENSE+` (netlist 12-15), about 4 Ohm, 200 mA part. At 14.7 V it would put amps into the 47 uF. The posts are now read first; over 2.5 V from OUT+ the self-test is refused with "`dis 1` first".
- `k1 1` is refused when the posts are charged more than 0.5 V above the setpoint: the charge would go into the board.

## Limits

- Posts above 2.5 V still need `dis 1` before `en cos 1`.
- An unloaded ramp to 15 V takes 22 ms in the model (15 ms before): the cost of the soft start.
- The model has no CC loop. Loop gains run are 1, 3 and 20 A/V. BetterSPICE gives about 2.6 in MID and 75 in HIGH, so HIGH at full speed is not covered: the time step cannot run it.
- The first sweep used 0.3 A/V as the slowest loop. With 4700 uF it still tripped in 4 to 8 of 120 cases. It was replaced by 1 A/V because it is slower than MID in BetterSPICE; LOW is that slow but cannot carry these currents. The 120 of 120 result is for the new range only.
- Charging pulses go over the limit for a few readings: up to 272 mA at a 20 mA limit and 304 mA at 100 mA (4700 uF, 20 A/V). The guard does not trip on them.

## Bench checks after the flash

1. Boot PASS, `selftest` PASS, posts empty.
2. 1000 uF on the posts, limit 100 mA, guard on: `vout 15`. Expect 15 V in about 0.2 s, no trip; `vset` shows how often the setpoint was held near OUT+.
3. `vout 0` with the capacitor at 15 V. Expect no OVP trip.
4. `k1 0`, `en cos 0`, `dis 1` to about 2 V, `dis 0`, `vout 0`, `en cos 1`. Expect self-test PASS. At 15 V expect "`dis 1` first".
5. Short at the lead ends at 5 V. Expect the guard to trip as before.
6. 10.7 step, 5.00 to 5.05 V, DC coupled, 2 ms/div. Expect under 1 ms.
7. `sense 1` again before any remote sense test.
