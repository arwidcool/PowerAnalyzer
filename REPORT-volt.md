# Voltage steps in the normal view

Branch volt-steps, engine only (`app/crates/pa-dsp`). Not installed, not looked at on the unit.

## Result
**No step got larger: 0 of 943 marked steps and starts in 32 recordings.** Compared is the largest single sample of each range, old against new, by over 1 uA.
The 20 mV step with nothing connected that drew -835 to +281 uA draws -11 to +18 now.

Worst single sample, uA, nothing drawn before and behind the step:

| Range | Before | After, at the same place | Worst after, anywhere |
|---|---|---|---|
| LOW | -32338 (lm12, 48.48 s, a start) | -43 +543 | -2694 (rpage-11, 101.23 s) |
| MID | -32328 (lm12, 48.48 s) | -1376 +2084 | +13577 (lm23, 0.12 s, a start) |
| HIGH | -53066 (rpage-23, 64.59 s) | the same | the same, left as it was |

With loads too: LOW -38161 to -31570, MID +213858 and HIGH +2612219 as before (starts of the H7).
Smaller in LOW: 270 of 862, in MID 40 of 705. The rest is as before, within 1 uA.

**So it is not solved everywhere.** The new way counts only where it proved better. Left as before: HIGH, MID next to HIGH, MID where the unit goes there at once, all beyond 40 ms.

## Cause
1. **The ADC adds to a reading of OUT+ by the current reading before it (`echo`).** Up to 11 mV in LOW, up and down again on the way, below zero too. OUT+ really rose by 3 mV and read
   11.5. The slope of that error times 44 uF was the -835 uA. "Load only" knew it at 3.3 V, the normal view did not. It repeats: records hours apart agree within 0.3 mV.
2. **10 mV steps:** the change LOW to MID pushes 14 to 20 mA for 0.1 ms into the capacitor, OUT+ jumps. Lines across that drew -2111 to -7963 uA in LOW before it.
3. **Small steps were often not corrected at all**, as the unit does not mark them as a move: 227 uA for 10 mV.

Not the cause: the time between voltage and current sample (0.03 mV at 0.5 mA).

## What changed
- `load.rs`: the echo as a table for 1, 2, 3.3, 4, 5, 8, 10, 12 and 14.8 V.
- `slope.rs`: in a step the longest line that agrees with the shorter ones, two lengths against each other so that a bend cancels, and an end at a rise's change to MID.
- `pair.rs`: which points use it. Steps of 3 to 25 mV up at 3.0 to 3.6 V in LOW: the loop of "Load only", for the step only.
- Only a subtraction. The measured current is not filtered, held or limited.

Taken out again, because steps got larger there. OUT+, the range and the unit's own marks decide, in the fourth line also whether LOW was over 300 uA:

| Where | Why |
|---|---|
| Trims of the unit, up to 3.5 mV | what the capacitor takes is less than the noise of the lines |
| Falls that start under 2.5 V | LOW is near its lower end and does not read all of it |
| Behind 40 ms | the end of a long ramp bends faster than the lines follow |
| MID, but behind a high current in LOW | tables there were fitted with the old lines |
| MID next to HIGH | the H7 moves OUT+ too fast: 214 mA became 340 |
| Output coming on with over 58 mV left | OUT+ goes down first |

A real step of 5 mV can count as a trim, when it moves OUT+ slowly: at 3.3, 8, 10, 12 and 14.8 V 5 mV up stayed as before (+99 uA at 8 V).

## Highest and lowest single sample, uA, nothing connected
| Record, time | Step | Range | Measured | Before | After |
|---|---|---|---|---|---|
| id1 12.70 s | 3.3 V +10 mV | LOW | -3 +227 | -443 +173 | -10 +17 |
| id1 27.18 s | 3.3 V +20 mV | LOW | -7 +446 | -786 +334 | -17 +17 |
| id1 41.65 s | 3.3 V +20 mV | LOW | -6 +447 | -835 +281 | -11 +18 |
| id1 0.52 s | 3.3 V -10 mV | LOW | -51 +2 | -51 +2 | -15 +10 |
| id1 29.49 s | 3.3 V -20 mV | LOW | -75 +2 | -25 +7 | -14 +12 |
| lm2 45.27 s | 1 V +1 V | LOW | -52 +627 | -4725 +8948 | -211 +41 |
| | | MID | +23 +8778 | -153 +11345 | -136 +248 |
| lm4 8.62 s | 4 V +1 V | LOW | -45 +559 | -2974 +3454 | -13 +46 |
| lm4 13.69 s | 5 V +3 V | LOW | -2 +553 | -3048 +4561 | -46 +31 |
| lm2 70.63 s | 8 V +4 V | LOW | -2 +543 | -5251 +5589 | -56 +33 |
| lm2 75.71 s | 12 V +3 V | LOW | -3 +536 | -9758 +12551 | -190 +29 |
| fl-43 45.00 s | start to 12 V | LOW | -5 +2669 | -27655 +26737 | -303 +553 |
| sa1 32.46 s | 2 V +5 mV | LOW | -2 +111 | -2 +111 | -15 +32 |
| sa1 27.12 s | 1 V +10 mV | LOW | -6 +202 | -2111 +84 | -37 +142 |
| sa1 45.54 s | 5 V +10 mV | LOW | -39 +213 | -4283 +506 | -25 +163 |
| sa1 2.54 s | 8 V +10 mV | LOW | -37 +202 | -7963 +34 | -34 +200 |
| | | MID | -1229 +19709 | -6100 +4655 | -1459 +4655 |
| sa1 20.98 s | 14.8 V +10 mV | LOW | -104 +201 | -7316 +63 | -79 +201 |
| | | MID | -1311 +19869 | -2670 +12481 | the same |
| sa1 28.72 s | 1 V +50 mV | LOW | -10 +423 | -821 +273 | -148 +59 |
| sa1 35.66 s | 2 V +100 mV | LOW | -18 +155 | -1519 +311 | -52 +73 |
| sa1 18.04 s | 12 V +200 mV | LOW | -72 +262 | -535 +267 | -153 +227 |

One side alone can be further out while the other shrinks: 8 V +10 mV has +34 before and +200 after, for -7963 to -34.

## Fit and proof
**The new recording (sa1) is 50 s long, not 100. It holds 8, 10, 12, 14.8 V of round 1 and 1, 2, 3.3, 5 V of round 2. No voltage is in it twice, so round 1 against round 2 was not
possible.** I split by the size of the step: the echo table is made from 5, 20 and 100 mV, those of 10, 50 and 200 mV prove it.

| sa1, LOW, rises | Steps | Smaller | Larger | Worst before | Worst after |
|---|---|---|---|---|---|
| Fit: 5, 20, 100 mV | 23 | 8 | 0 | -1519 | +282 |
| Proof: 10, 50, 200 mV | 24 | 15 | 0 | -7963 | +263 |

Falls in LOW: fit 13 of 24 smaller, proof 12 of 24, none larger. Worst +413 and +440, both at 1.1 to 1.2 V, as before.

- That proves the table. **The rules in the list "Taken out" and the length of the cube (0.46 ms) were set while looking at all of sa1 and at the old records**, so for them there is no
  unseen proof. A second recording would be one.
- Above about 100 uA (10 V: 230) the table comes from one to four rises a voltage of the old records. 1, 10 and 14.8 V there are taken from their neighbours.

## A load inside the step
- **A real resistor (lm4, 125.44 s, 4 to 5 V):** LOW measured -51 +237, before -138 +289, now -29 +256. The load goes from 91 to 133 uA.
- **A load put in through capacitor, shunt, loop and echo (`vload`):** 50 uA for 5 ms and 80 uA for 0.3 ms, at 751 places. Furthest sample from the true load over 3 uA further off than before: 2.
  id1 10.18 s 44 to 49 uA, sa1 20.57 s 77 to 87 uA.
- **lmwhole with the echo that the real ADC adds:** lm17 LOW, 1 % to 99 % of the samples: -271 to 168 % of the load before, now 103.28 to 103.29, as away from steps. lm14: as before,
  -287 to 374 %, since those are trims. MID as before.
- **lmwhole as it was:** lm17 LOW, 90 % of the samples up to 106.1 %, 99 % up to 106.7. It lifts the current code but not the reading of OUT+ behind it. The real ADC does both, so the tool
  has the word `echo` for that now.

## Checks
| Check | Result |
|---|---|
| `cargo test --release -p pa-dsp` | 122 passed, 0 failed |
| wasm build and app tests, own folder | 668 passed, 0 failed |
| Where old and new differ, 7 records, every bit | only from 4.5 ms before to 45 ms behind a mark |
| "Load only", 4 records | 0 of 284 steps larger, LOW 29135 to 918 |
| Processor time, best of 3, sa1 with 5 steps a second | 9.08 to 9.39 % of a core, +3 % |

The PC was busy, single runs were up to twice as long, old and new.
On the way the full run also found a fault of mine: with nothing to subtract a step never ended and the engine slowed down. Repaired.

## Tried, not in
| Tried | Why not |
|---|---|
| Echo off, lines as before | 12 V still -9382 +9765 |
| Echo row of 2 V from one rise | 10 mV up drew -947 for 200 |
| Shorter lines in LOW | spikes to 204 uA in falls at 8 to 12 V |
| Its own level of OUT+ on each side of LOW to MID | MID 620 to 1005 |
| Echo from the records of 12-27 | other values than on 12-29 |

## Left
- MID up to 12 mA for 0.1 ms at LOW to MID: real charge of LOW's drop, the table for it (swap.rs) does not fit there. This is the largest one left at small steps.
- HIGH in fast falls, -17 mA in single samples.
- LOW up to +440 uA in falls of 100 and 200 mV near 1 V.
- 5 mV up at 3.3, 8, 10, 12 and 14.8 V.
- The echo depends on the ADC timing. A firmware that changes that needs a new table: `vecho`.

## What's new line
Voltage steps: far less of the unit's own capacitor in the current.

## Tools
`vsteps` (every step, single samples), `vview` (one step), `vecho` (the table), `vload` (a load put in), `vdiff` (where two builds differ), `vsame`, `vmarks`.
