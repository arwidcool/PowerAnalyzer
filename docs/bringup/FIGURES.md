# PowerAnalyzer bring-up: figures and data index

Every capture and graph from bring-up, by stage. Rebuilt 2026-12-14. Copies of the session scratchpad; originals untouched.
Times are file times (local). Status: **LATEST** = the capture that stands; superseded = replaced by a later capture;
historic = investigation record; invalid = probe off the node or no reading; reference = datasheet or model.
`[M]` = model figure. Results: [RESULTS.md](RESULTS.md).

## Bench captures (Rigol scope, `scope_meas.py` or earlier scripts)

| File | Stage / step | What it shows | Date | Status |
|---|---|---|---|---|
| `S4-data/ac_10v_high.png` | S4 fix-c | 10 V high, AC 1x | 12-14 04:02 | superseded |
| `S4-data/ac_15v_auto.png` | S4 fix-c | 15 V auto 26 mV pp at 250 kHz | 12-14 04:02 | superseded |
| `S4-data/ac_15v_high.png` | S4 fix-c | 15 V high 11 mV pp AC 1x | 12-14 04:02 | superseded |
| `S4-data/ac_15v_low.png` | S4 fix-c | 15 V low 26 mV pp at 250 kHz | 12-14 04:02 | superseded |
| `S4-data/adj_1v.png` | S4 4.3g | COS_ADJ, 1 V out | 12-14 04:02 | historic |
| `S4-data/adj_5v.png` | S4 4.3g | COS_ADJ 1.55-1.62 V, dips ~1.2 V, 5 V out | 12-14 04:02 | historic |
| `S4-data/ao_auto.png` | S4 fix-a | auto 4.78-5.76 V at 201 Hz | 12-14 04:02 | superseded |
| `S4-data/ao_high.png` | S4 fix-a | after AO3400A, high, no reading | 12-14 04:02 | invalid |
| `S4-data/ao_high_mid.png` | S4 fix-a | high range 4.972 V, 20 mV pp | 12-14 04:02 | superseded |
| `S4-data/ao_high_zoom.png` | S4 fix-a | high range zoom, no reading | 12-14 04:02 | invalid |
| `S4-data/ao_idle.png` | S4 fix-a | after AO3400A, idle view | 12-14 04:02 | invalid |
| `S4-data/ao_low.png` | S4 fix-a | low 3.97-5.93 V at 128 Hz | 12-14 04:02 | superseded |
| `S4-data/ao_wide.png` | S4 fix-a | high range wide view ~4.88 V | 12-14 04:02 | superseded |
| `S4-data/auto_5v.png` | S4 4.3j | range auto, 5 V | 12-14 04:02 | superseded |
| `S4-data/auto_5v_high.png` | S4 fix-b | 5 V high re-check | 12-14 04:02 | superseded |
| `S4-data/b_10v_auto.png` | S4 fix-b | 10 V auto, second set | 12-14 04:02 | superseded |
| `S4-data/b_10v_high.png` | S4 fix-b | 10 V high, second set | 12-14 04:02 | superseded |
| `S4-data/b_5v_auto.png` | S4 fix-b | 5 V auto, second set | 12-14 04:02 | superseded |
| `S4-data/b_5v_high.png` | S4 fix-b | 5 V high, second set | 12-14 04:02 | superseded |
| `S4-data/b_5v_low.png` | S4 fix-b | 5 V low, second set | 12-14 04:02 | superseded |
| `S4-data/back5_low.png` | S4 fix-b | 5 V low back on | 12-14 04:02 | superseded |
| `S4-data/c45_1v.png` | S4 4.3e | foldback node flat ~0 V, 1 V out | 12-14 04:02 | historic |
| `S4-data/c45_5v.png` | S4 4.3e | foldback node flat ~0 V, 5 V out | 12-14 04:02 | historic |
| `S4-data/c_10v_auto.png` | S4 fix-b | 10 V auto | 12-14 04:02 | superseded |
| `S4-data/c_10v_high.png` | S4 fix-b | 10 V high | 12-14 04:02 | superseded |
| `S4-data/c_10v_low.png` | S4 fix-b | 10 V low | 12-14 04:02 | superseded |
| `S4-data/c_5v_auto.png` | S4 fix-b | 5 V auto 36 mV pp | 12-14 04:02 | superseded |
| `S4-data/c_5v_high.png` | S4 fix-b | 5 V high 31 mV pp, 10 mV/div | 12-14 04:02 | superseded |
| `S4-data/c_5v_low.png` | S4 fix-b | 5 V low 26 mV pp at 250 kHz | 12-14 04:02 | superseded |
| `S4-data/cap_10v_auto.png` | S4 fix-c | 10 V auto 29 mV pp | 12-14 04:02 | superseded |
| `S4-data/cap_10v_high.png` | S4 fix-c | 10 V high 19 mV pp | 12-14 04:02 | superseded |
| `S4-data/cap_10v_low.png` | S4 fix-c | 10 V low 29 mV pp | 12-14 04:02 | superseded |
| `S4-data/cap_15v_auto.png` | S4 fix-c | 15 V auto, probe lost contact | 12-14 04:02 | invalid |
| `S4-data/cap_15v_high.png` | S4 fix-c | 15 V high, probe lost contact | 12-14 04:02 | invalid |
| `S4-data/cap_15v_low.png` | S4 fix-c | 15 V low, probe lost contact | 12-14 04:02 | invalid |
| `S4-data/cv_1v.png` | S4 4.3h | CV_OUT at 4.97 V rail, dips 4.3 V at 150 Hz | 12-14 04:02 | historic |
| `S4-data/cv_5v.png` | S4 4.3h | CV_OUT dips to 3.5 V, 5 V out | 12-14 04:02 | historic |
| `S4-data/dc_10v_fit.png` | S4 sweep DC | 10 V DC 10x, after MCU swap | 12-14 04:02 | **LATEST** |
| `S4-data/dc_15v_auto.png` | S4 sweep DC | 15 V auto | 12-14 04:02 | **LATEST** |
| `S4-data/dc_15v_fit.png` | S4 sweep DC | 15 V DC, after MCU swap | 12-14 04:02 | **LATEST** |
| `S4-data/dc_15v_high.png` | S4 sweep DC | 15 V high | 12-14 04:02 | **LATEST** |
| `S4-data/dc_15v_low.png` | S4 sweep DC | 15 V low | 12-14 04:02 | **LATEST** |
| `S4-data/dc_1v_fit.png` | S4 sweep DC | 1 V DC 10x, after MCU swap | 12-14 04:02 | **LATEST** |
| `S4-data/dc_5v_fit.png` | S4 sweep DC | 5 V DC 10x, after MCU swap | 12-14 04:02 | **LATEST** |
| `S4-data/fb_2ms.png` | S4 4.3b | FB_LM: 0.79 V in burst, 1.056 V after | 12-14 04:02 | historic |
| `S4-data/fb_50us.png` | S4 4.3b | FB_LM growing oscillation in burst | 12-14 04:02 | historic |
| `S4-data/fix1_10v_auto.png` | S4 fix-b | 10 V auto 0.40 V pp 117 Hz | 12-14 04:02 | superseded |
| `S4-data/fix1_10v_high.png` | S4 fix-b | 10 V high 111 mV pp | 12-14 04:02 | superseded |
| `S4-data/fix1_10v_low.png` | S4 fix-b | 10 V low 0.44 V pp | 12-14 04:02 | superseded |
| `S4-data/fix1_15v_auto.png` | S4 fix-b | 15 V auto | 12-14 04:02 | superseded |
| `S4-data/fix1_15v_high.png` | S4 fix-b | 15 V high | 12-14 04:02 | superseded |
| `S4-data/fix1_15v_low.png` | S4 fix-b | 15 V low | 12-14 04:02 | superseded |
| `S4-data/fix1_1v_auto.png` | S4 fix-b | 1 V auto | 12-14 04:02 | superseded |
| `S4-data/fix1_1v_high.png` | S4 fix-b | 1 V high | 12-14 04:02 | superseded |
| `S4-data/fix1_1v_low.png` | S4 fix-b | 1 V low | 12-14 04:02 | superseded |
| `S4-data/fix1_auto.png` | S4 fix-b | 5 V auto 34 mV pp, flat | 12-14 04:02 | superseded |
| `S4-data/fix1_high.png` | S4 fix-b | 5 V high 27 mV pp | 12-14 04:02 | superseded |
| `S4-data/fix1_low.png` | S4 fix-b | 5 V low 34 mV pp, flat | 12-14 04:02 | superseded |
| `S4-data/fix_1v.png` | S4 4.3i | pump on, range high, 1 V: 0.996 V flat | 12-14 04:02 | superseded |
| `S4-data/fix_5v.png` | S4 4.3i | pump on, range high, 5 V | 12-14 04:02 | superseded |
| `S4-data/fix_5v_low.png` | S4 4.3j | pump on, range low, 5 V: still cycling | 12-14 04:02 | superseded |
| `S4-data/look15.png` | S4 fix-c | 15 V probe check | 12-14 04:02 | invalid |
| `S4-data/look2.png` | S4 sweep DC | scope set-up check, 1.005 V 15.7 mV pp | 12-14 04:02 | superseded |
| `S4-data/now.png` | S4 4.3h | CV_OUT, live view | 12-14 04:02 | historic |
| `S4-data/now_high.png` | S4 4.3i | range high 5 V: 4.960 V, 46 mV pp | 12-14 04:02 | superseded |
| `S4-data/null.png` | S4 4.3g | COS_ADJ, extra capture | 12-14 04:02 | historic |
| `S4-data/out_auto.png` | S4 4.3 | OUT+ range auto | 12-14 04:02 | superseded |
| `S4-data/out_high.png` | S4 4.3 | OUT+ range high | 12-14 04:02 | superseded |
| `S4-data/out_low.png` | S4 4.3 | OUT+ low range, probe off | 12-14 04:02 | invalid |
| `S4-data/out_wide.png` | S4 4.3 | OUT+ probe check: wrong pad, 0 V | 12-14 04:02 | invalid |
| `S4-data/q1.png` | S4 fix-b | quick look | 12-14 04:02 | superseded |
| `S4-data/rng_auto.png` | S4 4.3j | range auto, 5 V: 200 Hz cycle | 12-14 04:02 | superseded |
| `S4-data/rng_high.png` | S4 4.3i | range high, 5 V | 12-14 04:02 | superseded |
| `S4-data/rng_low.png` | S4 4.3j | range low, 5 V: cycle | 12-14 04:02 | superseded |
| `S4-data/scope1.png` | S4 4.3 | VPRE sawtooth 5.15-6.45 V at 124-127 Hz | 12-14 04:02 | superseded |
| `S4-data/scope2.png` | S4 4.3 | VPRE sawtooth, second view | 12-14 04:02 | superseded |
| `S4-data/setup_dc.png` | S4 sweep DC | DC 10x set-up | 12-14 04:02 | superseded |
| `S4-data/step_low_10_0.5.png` | S4 step | low range 10 -> 9 V step, no cycling | 12-14 04:02 | **LATEST** |
| `S4-data/step_low_15_0.5.png` | S4 step | low range 15 -> 13.5 V step, no cycling | 12-14 04:02 | **LATEST** |
| `S4-data/sw2_1us.png` | S4 4.3a | switch node burst, 1 us/div | 12-14 04:02 | historic |
| `S4-data/sw2_200us.png` | S4 4.3a | switch node burst, 200 us/div | 12-14 04:02 | historic |
| `S4-data/sw2_5ms.png` | S4 4.3a | switch node: ~220 us burst then 8 ms silence | 12-14 04:02 | historic |
| `S4-data/sw3_2us.png` | S4 4.3a | burst detail, 1.05 MHz clock | 12-14 04:02 | historic |
| `S4-data/sw3_50us.png` | S4 4.3a | burst detail, irregular pulses | 12-14 04:02 | historic |
| `S4-data/sw_1us.png` | S4 4.3a | buck switch node, 1 us/div | 12-14 04:02 | superseded |
| `S4-data/sw_2ms.png` | S4 4.3c | switch node with 91 uF: continuous 1.008 MHz | 12-14 04:02 | historic |
| `S4-data/sw_5ms.png` | S4 4.3a | buck switch node, 5 ms/div (probe off node) | 12-14 04:02 | superseded |
| `S4-data/u16_1v.png` | S4 4.3 | tracking amp node at 1 V out | 12-14 04:02 | historic |
| `S4-data/v154_64744.png` | S4 15.4 V | vset raw 64744 | 12-14 04:02 | superseded |
| `S4-data/v154_64950.png` | S4 15.4 V | vset raw 64950 | 12-14 04:02 | superseded |
| `S4-data/v154_vout_15.4.png` | S4 15.4 V | vout 15.4: 15.324-15.344 V | 12-14 04:02 | **LATEST** |
| `S4-data/v154_vset_raw_64950.png` | S4 15.4 V | vset raw 64950: 15.373-15.393 V | 12-14 04:02 | **LATEST** |
| `S4-data/vldo_2ms.png` | S4 4.3d | VLDO cycling after cap removed | 12-14 04:02 | historic |
| `S4-data/vldo_iset200.png` | S4 4.3d | VLDO 4.0-5.94 V at 125 Hz, ISET 200 mA | 12-14 04:02 | historic |
| `S4-data/vldo_q10_1v.png` | S4 4.3f | VLDO 0.42-1.65 V at 150 Hz, 1 V out | 12-14 04:02 | historic |
| `S4-data/vldo_q10_5v.png` | S4 4.3f | VLDO 4.0-5.93 V at 125 Hz, 5 V out | 12-14 04:02 | historic |
| `S4-data/vpre5_elko.png` | S4 4.3c | VPRE with 91 uF: still 132 Hz 4.75-6.3 V | 12-14 04:02 | historic |
| `S4-data/vpre_ac_0.000001.png` | S4 4.7 | VPRE ripple 15 V, 1 us/div: 7.7 mV pp | 12-14 04:02 | **LATEST** |
| `S4-data/vpre_ac_0.002.png` | S4 4.7 | VPRE ripple 15 V, 2 ms/div: 12.7 mV pp | 12-14 04:02 | **LATEST** |
| `S4-data/x.png` | S4 4.3 | probe search, off node | 12-14 04:02 | invalid |
| `S4-data/x2.png` | S4 4.3 | probe search, off node | 12-14 04:02 | invalid |
| `S7-data/pmp72b.png` | S7 7.2 | CHR_PMP_VCC second view | 12-14 04:02 | superseded |
| `S7-data/pmp72d.png` | S7 7.2 | failed x10 fit | 12-14 04:02 | invalid |
| `S7-data/pmp72h.png` | S7 7.2 | trace below screen | 12-14 04:02 | invalid |
| `S7-data/pmp72look.png` | S7 7.2 | CHR_PMP_VCC 1.435 V on 1x setting | 12-14 04:02 | **LATEST** |
| `S7-data/pmp72w.png` | S7 7.2 | wide view 5 V/div | 12-14 04:02 | superseded |
| `S7-data/pwm71.png` | S7 7.1 | CHRG_PWM 250 kHz 15 % | 12-14 04:02 | **LATEST** |
| `S8-data/dcchk.png` | S8 8.5 | scope DC 4.96 V vs Keithley 5.0145 V | 12-14 03:56 | **LATEST** |
| `S8-data/gate1.png` | S8 8.4 | MID_CMP to 2 R bypass gate 0.6/1.8/4.75 us | 12-14 03:56 | **LATEST** |
| `S8-data/hcmp1.png` | S8 8.1 | HIGH_CMP ~7.5 ms chatter at 3.22 V | 12-14 04:02 | superseded |
| `S8-data/ina240f92-18.png` | S8 8.3 | INA240 datasheet: bias vs temperature (Fig 7-16) | 12-14 04:02 | reference |
| `S8-data/ina240p-08.png` | S8 8.3 | INA240 datasheet: input bias vs common mode (Fig 7-14) | 12-14 03:56 | reference |
| `S8-data/outp1.png` | S8 8.1 | OUT+ AC kicks +40/-50 mV | 12-14 04:02 | superseded |
| `S8-data/pickup.png` | S8 8.5 | probe tip shorted: 33-45 mV pp pickup | 12-14 03:56 | **LATEST** |
| `S8-data/s85_high_mid.png` | S8 8.5 | high->mid step < 5 mV | 12-14 03:56 | **LATEST** |
| `S8-data/s85_low_mid.png` | S8 8.5 | low->mid step < 5 mV | 12-14 03:56 | **LATEST** |
| `S8-data/s85_mid_high.png` | S8 8.5 | mid->high +19.3 mV ~0.2 ms | 12-14 03:56 | **LATEST** |
| `S8-data/s85_mid_low.png` | S8 8.5 | mid->low step < 5 mV | 12-14 03:56 | **LATEST** |
| `S8-data/s85b.png` | S8 8.5 | range step under noise, untriggered | 12-14 04:02 | superseded |
| `S8-data/two1.png` | S8 8.1 | two-channel try, CH1 off node | 12-14 04:02 | invalid |
| `S8-data/two2.png` | S8 8.1 | HIGH_CMP + VLDO AC: the ~160 Hz mechanism | 12-14 04:02 | **LATEST** |
| `S8-data/vldo1.png` | S8 8.1 | VLDO ramp 90 mV, drop 100 mV, 135 Hz | 12-14 04:02 | superseded |

## Model figures (CV-loop fix, BetterSPICE)

| File | Stage | What it shows | Date | Status |
|---|---|---|---|---|
| `S4-cv-range-fix-figures/01-model-low-5V-as-built.png` | S4 model | model low 5V as built [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/02-model-low-1V-as-built.png` | S4 model | model low 1V as built [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/03-model-auto-5V-kick-as-built.png` | S4 model | model auto 5V kick as built [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/04-low-15V-as-built-vs-dual-loop.png` | S4 model | low 15V as built vs dual loop [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/05-auto-15V-100uF-as-built-vs-dual-loop.png` | S4 model | auto 15V 100uF as built vs dual loop [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/06-dual-loop-low-15V-1000uF.png` | S4 model | dual loop low 15V 1000uF [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/07-high-15V-2p9A-step.png` | S4 model | high 15V 2p9A step [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/08-ct-tolerance-tail.png` | S4 model | ct tolerance tail [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/09-dual-loop-low-1V-step.png` | S4 model | dual loop low 1V step [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/10-value-only-c39-22nF-start-up.png` | S4 model | value only c39 22nF start up [M] | 12-13 | reference |
| `S4-cv-range-fix-figures/11-low-5V-as-built-vs-recommended.png` | S4 model | low 5V as built vs recommended [M] | 12-13 | LATEST |
| `S4-cv-range-fix-figures/12-auto-15V-100uF-as-built-vs-recommended.png` | S4 model | auto 15V 100uF as built vs recommended [M] | 12-13 | LATEST |
| `S4-cv-range-fix-figures/13-recommended-low-15V-1000uF.png` | S4 model | recommended low 15V 1000uF [M] | 12-13 | LATEST |
| `S4-cv-range-fix-figures/14-high-15V-2p9A-step-recommended.png` | S4 model | high 15V 2p9A step recommended [M] | 12-13 | LATEST |
| `S4-cv-range-fix-figures/15-start-up-ramp-recommended.png` | S4 model | start up ramp recommended [M] | 12-13 | LATEST |
| `S4-cv-range-fix-figures/16-recommended-low-1V-step.png` | S4 model | recommended low 1V step [M] | 12-13 | LATEST |

## Earlier manual figures (2026-12-12)

`figures/fig-*.png`: board maps, headers, power tree, setup and start-up figures for the bring-up manual
(`PowerAnalyzer-SMU-Master-and-Bringup.pdf`). Reference, not results.

## Data files and console logs

Sweeps, serial output and the scripts that made them. `console-*.log` = the script's console output taken from the session record.

`S0-data/boot_main.txt`, `S0-data/repro.txt`, `S0-data/repro2.txt`, `S0-data/rescue.log`, `S0-data/rescue2.log`, `S0-data/ser_clock.txt`, `S0-data/soak_live.txt`, `S0-data/soak_safe.txt`, `S4-data/build154.log`, `S4-data/console-meas.log`, `S4-data/console-runtest.log`, `S4-data/console-s43.log`, `S4-data/console-s44.log`, `S4-data/console-scope.log`, `S4-data/console-sweep.log`, `S4-data/console-sweepdc.log`, `S4-data/console-v154.log`, `S4-data/console-vpre_meas.log`, `S5-data/console-s5.log`, `S6-data/console-click.log`, `S6-data/console-iavg.log`, `S6-data/console-idelta.log`, `S6-data/console-iload.log`, `S6-data/console-s6.log`, `S6-data/console-s66.log`, `S7-data/console-hand.log`, `S7-data/console-hiI.log`, `S7-data/console-hiI3.log`, `S7-data/console-inv.log`, `S7-data/console-s710.log`, `S7-data/console-s79.log`, `S7-data/console-settle.log`, `S8-data/8.1-lowmid-sweep-100nF.txt`, `S8-data/8.3-lowmid-coarse-first-try.txt`, `S8-data/8.3-lowmid-pot39k3-6-12V.txt`, `S8-data/8.3-lowmid-pot39k3-9.8-15V.txt`, `S8-data/8.3-midhigh-10V-15V.txt`, `S8-data/8.3-midhigh-1V.txt`, `S8-data/build.log`, `S8-data/build2.log`, `S8-data/build3.log`, `S8-data/console-dcchk.log`, `S8-data/console-gate.log`, `S8-data/console-hk.log`, `S8-data/console-in1.log`, `S8-data/console-ld.log`, `S8-data/console-lowmid2.log`, `S8-data/console-mid3.log`, `S8-data/console-park.log`, `S8-data/console-relb.log`, `S8-data/console-s81.log`, `S8-data/console-s85.log`, `S8-data/console-sw.log`, `S8-data/console-two.log`


Scripts (`*.py`, `*.sh`) sit next to their data in each `S<n>-data/` folder.
