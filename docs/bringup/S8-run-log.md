# S8 run log: hardware auto-range, 2026-12-14

Raw data, captures and the scripts that made them: `S8-data/`. `[V]` measured, `[I]` inferred, `[M]` model.
Firmware: chatter holds at both boundaries plus fast release (build 2026-12-14 03:03, known-good). Uncalibrated.

## Results

| Step | Setup | Result | Expect | Verdict |
|---|---|---|---|---|
| 8.1 low/mid trip | 9.07 k on the posts, `sweep` one code at a time, 3.0-3.4 V | trips 0.33-0.36 mA (3.04-3.28 V), chatters inside the band | 0.444 mA [M] | PASS as a band [V] |
| 8.2 mid/high trip | KP184 CC staircase, 5 V | chatter band 27.5-33 mA | 30.0-30.5 mA [M] | PASS as a band [V] |
| 8.3 mid/high vs voltage | KP184 CC 20-40-20 mA, hold off | 1 V: 24-35 mA. 10 V: 25-35 mA. 15 V: 25-35 mA. Centre ~30 mA, no shift | no shift | PASS [V] |
| 8.3 low/mid vs voltage | pot 39.31 k, `sweep` 1 ms per code, 6-12 V | up 8.17 V = **0.208 mA**, down 7.62 V = **0.194 mA** (DUT current) | ~0.35 mA | shifts, cause found (below) [V] |
| 8.3 low/mid 1 V | pot 3.131 k, `sweep` 2 ms per code, 0.6-1.5 V | up 1.44 V = **0.460 mA**, down 1.33 V = **0.424 mA** | 0.444 mA [M] | PASS, matches model [V] 12-14 |
| 8.3 low/mid 15 V | pot 80.04 k, `sweep` 2 ms per code, 10-15 V | up 14.00 V = **0.175 mA**, down 12.86 V = **0.160 mA** (chatters at the down edge, hold off) | falls with V (INA240 bias) | done [V] 12-14 |
| 8.4 chatter | firmware hold | LOW/MID sweep 846 -> 46 edges; 30 mA held HIGH, VLDO steady 5.015 V; both fast releases work | no oscillation | PASS [V] |
| 8.5 range-change step | scope CH2 on OUT+, AC, HF-reject trigger, 50 us smoothing | mid->high +19.3 mV, settles ~0.2 ms; low->mid, mid->low, high->mid under 5 mV | +48.5 / +63.6 mV max | PASS [V] |

## Chatter and the firmware hold (8.4)

| Firmware | Low/mid sweep edges | 30 mA parked at 5 V |
|---|---|---|
| 47 nF filter only | 3012 | |
| 100 nF filter only | 846 | MID_CMP ~800 edges in 12 s |
| Hold, low/mid only | 46 | |
| Hold, both boundaries | 46 | held HIGH from 1.4 s, VLDO 5.014-5.017 V, no faults |

- Mechanism: each range switch steps OUT+ ~46 mV; the CV loop recharges the 47 uF output over ms; that current exceeds the comparator hysteresis [V scope].
- Hold: 6 HIGH_CMP edges in 50 ms -> hold MID; 6 MID_CMP edges in 150 ms -> hold HIGH. Up-range stays hardware-fast (MID_CMP falling releases a Mid hold in the ISR).
- Release test A (high hold, 30 mA -> load off): released by "IN2 fast" within the first 0.7 s poll, back to auto, no faults [V].
- Release test B (mid hold, 3.12 V on 9.07 k -> 0.5 V): released by "IN1 fast" within the first 0.5 s poll [V].
- Gate drive: MID_CMP falling to 2 R bypass FET gate 10/50/90 % = 0.6 / 1.8 / 4.75 us [V scope]. Full up-range time not measured (needs a fast load step).

## Low/mid trip shift: INA240 input bias step (8.3)

The three INA240 shunt amps run on +3.3V. Above ~3.5 V on OUT+ each input pin draws ~75 uA instead of ~15 uA
(datasheet Fig 7-14, `S8-data/ina240p-08.png`). Pins sit on `20mR_OUT`, `2R_OUT` and `OUT+`, so that current flows
through the shunts. It is real current, measured correctly, but not DUT current.

No-load check, K1 open, range low, 32-read means (`cmchk2.py`):

| OUT+ | 1 V | 3 V | 4 V | 5 V | 7 V | 9 V | 7 V | 5 V |
|---|---|---|---|---|---|---|---|---|
| 2 R amp (IN1) | 50.12 mV | 52.00 | 58.14 | 59.13 | 59.39 | 59.85 | 59.50 | 58.95 |
| 200 R amp (IN0) | 44.5 mV | 105.6 | 311.4 | 334.8 | 349.7 | 365.5 | 345.5 | 329.3 |

- IN1 spread 0.4-0.7 mV per point; the +8 mV step (~200 uA) is reversible, so not drift or noise [V].
- With the pot (`cmchk.py`): IN1 minus 40 mV/mA x I = 49.9, 52.1, 59.1, 59.5, 59.8 mV at 1, 3, 5, 7, 9 V [V].
- Effect: low/mid comparator sees the extra current, so it up-ranges early at high voltage. Safe.
- Fix: calibration step 14.7 in TEST-PLAN.md (zero-load table per range vs OUT+, subtracted in firmware).

### Why the simulations missed it
- The TI INA240A1 PSpice model (SBOMBE4, v2.0) has the bias step, but fixed at 5 V input (`VCMBRK = 5`, 65 uA per pin), the datasheet's VS = 5 V curve. On this board VS is +3.3V, so the real step sits near 3.5 V [V lib, V bench].
- The low/mid trip was only simulated at 3.22 V, below the model's 5 V step; the 1 V bench trip (0.460 mA) matches the model (0.444 mA). No sim swept the low/mid trip against OUT+.
- The sims that did run above 5 V looked at the CV loop, the mid/high trip and the zero-load error, not the low/mid trip.

## Other notes

- OUT+ on the scope shows ±40 mV spikes at 20 MHz bandwidth; probe tip shorted to its own ground clip at the posts shows 33-45 mV pp of the same. Probe pickup, not output noise [V].
- Hysteresis-resistor change simulated (agent, 2026-12-14): model only chatters with an invented 2.2 mA rms disturbance. Not adopted; the firmware hold fixes it on the bench.
- Spec changes from board mods (model): 2.9 A step 157 -> 55 mV; range-change step 46/48 -> +31/-5 mV; HIGH_CMP filter 221 -> 470 us; down-ranging ~0.9/1.8 ms.

## Open

- Full up-range time with a fast load step.
- IN2 reads ~3 mA low at 30 mA (pedestal, S14).
