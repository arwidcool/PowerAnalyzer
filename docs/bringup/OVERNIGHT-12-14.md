# Overnight 12-14 to 12-15: out-of-spec list and fix plan

Owner, 12-14 07:15: after the low-range agent finishes, fix everything else on the board that fails spec, from our
measurements, the agreed way (value swaps first, then stacked parts, bodges last; firmware where it is a firmware
item). No unfinished work. Usage cap 62 % weekly (55 % at 07:15). Final report in HTML.
No bench, no flashing overnight: hardware fixes are proven in the model against the bench data; firmware is built
and checked, not flashed. Each fix comes with a bench check for the owner.

## Failing spec, from RESULTS.md and the run logs

| # | Item | Measured | Spec | Kind | Who |
|---|---|---|---|---|---|
| 1 | Low/mid trip falls with OUT+ (INA240 bias step) | 0.46 mA at 1.4 V to 0.175 mA at 14 V; chatter | trip ~0.4-0.44 mA at any voltage, no chatter | hardware | Opus agent (running) |
| 2 | INA240 bias offset, low and mid ranges | ~71 µA zero-load at 5 V (200 Ω); ~200 µA (2 Ω); -2.6 % / -3.9 % at the bottom of range | spec accuracy after cal | hardware + cal | Opus agent (running) |
| 3 | Minimum output at `vout 0` | 70 mV | ≤ 30 mV (4.6) | owner: likely charged capacitors, not a fault. LAST item: first prove in the model whether 70 mV is decay or a standing level (note 2.4a also read 75 mV with the LDO off), then a bench check with a load; fix only if it is standing | Opus agent 2, last |
| 4 | Hard short holds ~67 mA whatever the limit | 66.9-67.8 mA at 1-100 mA limits | limit held, or output off | firmware F21 (+ hardware option) | Opus agent 2 decides hardware part; Sonnet builds F21 |
| 5 | LDO heat below ~3 V out at high current | 96 °C in 40 s bare, 83 °C with heatsink at 5.3 W | no thermal runaway at any setting | DROPPED by owner 12-14: he will try a lower buck floor on the bench | none |
| 6 | 24 V supply drop not logged | buck/LDO/pump off, no fault | logged fault | firmware | Sonnet |
| 7 | Low range exits early above 3.5 V | see 1 | resolution kept to 0.4 mA | firmware F20 (only if 1 needs it) | Sonnet after 1 |
| 8 | CC limit offset at low limits | +2.3-2.9 mA | S14 calibration | calibration | S14, not overnight |
| 9 | Pump 8.46 V above VLDO at 15 V | 8.46 V | ≥ 8.6 V | hardware | owner accepted, not reopened |

## Progress

- 14:10 Run closed. Agent 2 report checked (acceptance 9/9, firmware revert confirmed). HTML report: `overnight-12-14/report.html`, published as claude.ai/artifact/UVj5GR1AP2sRHXBnmPdBpy (brand check 0 FAIL). Usage 57 % weekly.

- 12:50 Items 1+2 DONE in sim (Opus): [S8-lowtrip-fix-report.md](S8-lowtrip-fix-report.md), 13/13 rows PASS, STATUS SOLVED. Checked against the run logs. Fix: R128 634 R, 20 k + 470 nF across R127, 2 lifted pins (200 R amp IN- to `OUT+_BUF`, 4.02 R in the 2 R amp IN+). VS 5 V option modelled: gives nothing, not recommended. Bench check open.
- 12:52 Items 4 then 3 started (Opus agent 2): report `S-overnight2-report.md`.
- 14:05 Items 4+3 DONE in sim (Opus agent 2): [S-overnight2-report.md](S-overnight2-report.md), 9/9 rows PASS, STATUS SOLVED. Item 4: fold FET 2N7002K, R72 1 k, C45 220 nF, fold gated by CC mode (2N7002K on `CV_OUT`, 1 M, one wire): short held at the limit 1 mA-3 A, CV at 0.1-1 V holds. Item 3: standing level, 2N7002K + 22 R pull-down on the fold node: 22-25 mV. No firmware change. Bench check open.

- 08:05 F26 fonts + firmware home screen DONE (Sonnet); side by side with the mockup checked by eye: matches.
- 07:40 F21 short guard + supply-drop fault DONE (Sonnet). Rechecked: both cores build, fw_rules clean, unit test ALL PASS. Note: V3F flash now 89.3 % (117,112 of 131,072 B) with the display + fonts work: 14 KB left.
- 07:22 owner: drop F22 (LDO heat); he tries a lower buck floor himself.
- 07:20 owner: minimum output probably works (charged caps); moved to last, prove first.
- 07:15 list made. Low-range agent running (chatter fix found in model, bodge-free search running).
