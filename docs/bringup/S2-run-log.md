# S2 run log: output buck (VPRE), 2026-12-13

Firmware: SourceEnable module (`en lmr 0|1`, PG_LMR edge report), rung "source en". EN_LMR driven low at boot.

| Step | Probe | Setting | Measured | Expect | Result |
|---|---|---|---|---|---|
| 2.0 | PG_LMR (firmware) | `en lmr 1` | HIGH 9 ms after enable | high | PASS: soft start normal |
| 2.1 | `VPRE`, C35 pad to pad | `en lmr 1` | 4.809 V | 4.80 V (4.75-4.85) | PASS (+9 mV, sim 4.779 V) |
| 2.2 | `PG_LMR`, R38 U12 end | buck on | 3.3 V | high | PASS |
| 2.3 | `SW`, L4 pad to U12 | buck on, no load | 1.01 MHz | 1.1 MHz ±10 % (0.99-1.21) | PASS, near the low edge (-8 %). R39 13 k on RT (U12.6) [V NL]. Record for CS §7 item 34 |
| 2.4 | input current | buck on, no load | +25 to 38 mA (owner's supply) | "a few mA" [I] | NOTED: buck runs forced PWM (steady 1.01 MHz at no load). Min-load sink Q10/Q11 on `VLDO` is biased from +12 V always; VLDO with the LDO off still to measure |
| 2.5 | PG_LMR, cycling | `en lmr 1`/`0`, 5 s each, x10 | PG up 9-10 ms every time, down at once (0 ms) | decays, PG low | PASS: 10/10 clean (cycle 1 had no rising edge: buck already on). Ends off |
| 2.4a | `VLDO`, C98 | LDO off (EN_COS low) | 75 mV | ~0 if the off LDO feeds nothing | PASS: min-load sink holds VLDO near 0, takes ~nothing through the off LDO. The 25-38 mA is the buck's own forced-PWM running cost |

**S2 done 2026-12-13.**

## Added 2026-12-14 (results rebuild)

| Step | Probe | Measured | Result | Date |
|---|---|---|---|---|
| 2.3b | buck switch node, scope, with 91 µF on `VPRE` | 1.008 MHz, continuous | consistent with 2.3 [V] | 12-13 05:56 |
| 4.7 | `VPRE` ripple at 15 V out, AC 1x (in S4) | 7.7 mV pp at 1 µs/div (4 mV triangle ~1.1 MHz); 12.7 mV pp at 2 ms/div | PASS [V] | 12-13 22:42 |
| 4.3k | `VLDO` − `VPRE`, Keithley (in S4) | floor ~4.80 V below 4.5 V out; 0.398-0.399 V headroom above | PASS [V] | 12-13 22:40 |

- Board change since S2: 91 µF 0.35 Ω electrolytic + 2 × 22 µF ceramic stacked on the `VPRE` caps (C36/C37), 12-13 ~21:38. See CHANGES.md.
