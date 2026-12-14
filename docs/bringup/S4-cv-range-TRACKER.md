# S4 CV-loop range oscillation: tracker

Owner goal: a proven, bulletproof fix by morning. Report with every fix option and its result, BetterSPICE look (no logo).
Rules: no respin (deadline 2026-12-31). Fix order: value changes, then stacked parts, then bodged passives (last resort).
Stable with almost any DUT capacitance. Keep CURRENT-SPEC or better. MID range included. Usage cap 50 % weekly.

## Facts proven on the bench (2026-12-13)
| Range (pump on) | VLDO | OUT+ |
|---|---|---|
| HIGH | 4.960 V, 45 mV pp | not read (probe slipped) |
| LOW | 3.96-5.95 V, 125-130 Hz | 4.83-5.2 V, rounded rise |
| AUTO | 4.75-5.5 V, 203 Hz | 4.78-5.5 V, sharp rise |
Pump off = both FETs off = LOW behaviour. Not the buck, not CC, not foldback. 91 uF on VPRE did nothing.

## Done
- ChargePump firmware (TIM11 PWM on CHRG_PWM, `pump`, `range`), flashed, known-good saved.
- Root cause: R_range x OUT+ cap inside the CV integrator loop; LDO source-only makes it a relaxation.
- Netlist: CV integrator R49 100k / C39 100 pF + R55 10k; LDO local divider R58 9.09k / R62 787R; U14 47 uF on VLDO via R35 0R; U18 47 uF hybrid polymer on OUT+.
- Auto binding: MID_CMP -> Q17 (2 R), HIGH_CMP -> Q18 (200 R), U33 PI3A412 clone.
- Datasheet facts: D:/BetterSPICE-temp/agents/cv-range/ds/DATASHEET-FACTS.md
- Model reproduces LOW (fast LDO model); AUTO decays in model, sustained on bench (open).

## Running
- Sim agent (Opus): full matrix, every fix tier, spec tables, report S4-cv-range-fix-report.md.
- Monitors: 5-min progress tick, stall watcher.

## To do
- [ ] Agent report with STATUS: DONE.
- [ ] Verify the agent's key claims myself (rerun 2-3 decisive runs, check rails, timestep).
- [ ] PCB check of every pad the recommended fix uses (EasyEDA, read only).
- [ ] Branded PDF via front-panel/tools/fp_report_build.py (new entry), check every page, pdffonts no Type 3.
- [ ] Bench confirmation steps for the owner.
- [ ] Memory + S4-run-log update.

## 30-minute reports (newest last)
- 07:45 Model reproduces LOW. Value-only fix (bigger C39) slows HIGH recovery 50-400x; needs C39 >= 3.3 uF to hold 1000 uF DUT. Dual loop from 20mR_OUT keeps HIGH at 83 mV / 54 us. Full cap matrix and spec tables running. Model fault flagged (CV_OUT outside rails in one run), agent fixing.

- 08:05 Rail flag resolved: op amp start-up artefact in the first 52 us only; all 174 runs stay in 0.05 V to 5.0 V after 1 ms. Plotter now draws min/max envelopes (no aliasing). Linear proof: a value-only fix needs C39 >= 3.3 uF to hold 1000 uF in LOW (seconds-slow), so the dual loop (fast from 20mR_OUT) leads. Dual loop in LOW, 1.0 V to 1.5 V step: stable, ~40 mV overshoot, settles ~100-150 ms. Full matrix still running (~175 runs done).

- 08:35 Draft report written (Tiers A-E). Recommended so far: dual loop A (Ct 47 nF C0G 20mR_OUT to VSENSE, Cb 246 nF across R50): stable all ranges, 0-1000 uF; HIGH 2.9 A step 83 mV / 58 us; cost LOW settles tens-hundreds ms, range change ~31 ms. No value-only fix passes (C39 22 nF: start-up overshoot to 15.6 V, HIGH recovery 7.9 ms). U18 changes fail. Firmware interim: lowest range MID; as built MID is stable 0-1000 uF. Steered: explore stacked combos (Cff on R45 + Cb on R50 + C39), speed up fix A's LOW settle, auto-range timing table, finish 5 V. Firmware: added `range mid` (built, not flashed).

- 09:05 Full draft report (339 lines): fix A stable in every range and voltage run, 0-1000 uF ceramic and electrolytic; datasheet-style spec tables written. Weakness found: A needs a 1 % Ct/Cb ratio trim (X7R drift gives ~60 mV tails). Steered to better blends: (a) R42 470 R-1 k + 47-100 uF ceramic to 20mR_OUT (tail few mV, no trim), (b) Ct into U40 buffer input via existing R154 (exact ratio, zero tail, ~49 mm wire). Agent now sweeping stacked combos (Cff on R45 + Cb on R50 + C39, the K-series) and the U18 series. LOW 5 V still stalls in ngspice.

- 09:25 New pick, no bodge: C39 100 pF -> 1 nF (board part C696907) + 3.3 nF stacked on R45. Model: stable all ranges, 0-1000 uF; 2.9 A step 56 mV / 40 us (spec 157 mV / 37 us); LOW/MID load dip 3 mV; range change +25/-5 mV; cost: VSET settle 15 ms to 1 %, 1 V/ms ramp lags 1.6 ms. Window: Cff 1-10 nF, C39 470 pF-2.2 nF. Steered: AC loop margins, robustness (LDO speed, U18 ESR/value, Cff -50 %), switched-pump AUTO sweeps, hot plug, short circuit, LOW 5 V.

- 09:45 Robustness and loop gain done for C39 1 nF + Cff 3.3/4.7 nF: stable for LDO amp x0.3/x3, U18 ESR 10-200 mR, U18 +-20 %, Cff -50 %, C39 +-10 %. AUTO slow ramps: no chatter; up-range +8 to +31 mV, down -1 to -5 mV, < 0.5 ms. Hot plug and 20 mR short: same peaks as built, no overshoot after. PM: HIGH 71 deg (crossover 267 kHz), MID 53-99 deg (as built 10-40), LOW 35-54 deg; weakest LOW 1000 uF 35-42 deg. LOW 5 V now runs. Steered: try a board-part pair for >= 45 deg, part voltage ratings, HIGH ringing bench check, firmware note.

## Open questions
- Why AUTO sustains on the bench but decays in the model.
- 10:05 Agent DONE. Recommended: C39 1 nF + Cff 3.3 nF C0G (or 4.7 nF X7R 25 V board part) on R45. My check (7 runs): 2.9 A step 55.1 mV / 37.4 us; fix LOW 4.95 V, 4.5 V 1000 uF, 10 V 1000 uF stable. Caveat: as-built model at 4.5 V rings and decays, the bench sustains, so the model is somewhat optimistic; bench checks are the proof. PCB: R45 and C39 0402 top, nets match. PDF built (27 pages, no Type 3, every page checked), sent. Prepublish: template gradient FAIL and 1V/5V header artefact remain, known. Next: bench checks section 10, after the owner's OK and parts change.
