# S3 run log: LDO on at zero, 2026-12-13

Firmware: `en cos` interlocked (buck on, PG_LMR high, ISET set, VSET 0), CS req #22 order, VSET ramp 1 V/ms at OUT+.
Setup: `en lmr 1`, `iset raw 173`, `vset raw 0`, then `en cos 1`.

| Step | Probe | Measured | Expect | Result |
|---|---|---|---|---|
| 3.0 | interlocks (LDO off) | refused: buck off, ISET unset, VSET not 0 | refuse | PASS |
| 3.2 | `VLDO`, C98 (meter) | 75 mV, same as with the LDO off (S2 2.4a) | < 60 mV [I], no jump | NOTE: no jump; the floor is a little over the inferred 60 mV. Spike not captured (scope was not on VLDO): redo in 3.6 |
| 3.3 | control node, R59/C39 junction | 4.662 V | 4.4-4.8 V | PASS |
| 3.4 | C45, Q13 base node | 0.639 V | ~0.6-0.8 V (tripped) | PASS: foldback tripped, Q13 on |
| 3.5 | `CC_REF`, R67 | 78 mV | 50-100 mV (INA_REF + Vce) | PASS: foldback pulls CC_REF down |
| 3.6 | C45 across `en cos 0` / `1` | 0.170 V off, 0.638 V on | resets low, trips again | PASS: D15 resets foldback, re-trips on enable |
| 3.2b | `VLDO`, C98, scope single trigger at 150 mV | off: 73.1 mV avg; on: 73.2 mV avg, 85 mV peak; no trigger | no spike | PASS: enable adds nothing to VLDO |

**S3 done 2026-12-13.** LDO enables without a spike, holds VLDO at its 73 mV floor, foldback trips at 0 V out and resets with EN_COS.
