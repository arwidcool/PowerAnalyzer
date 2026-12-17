# Zero reading and smooth steps: research and recommendations (2026-12-17)

Read-only research. No code, bench or flash. Items marked (inference) are mine, not from a source.
Items marked (not retrieved) are from memory and need checking before use.

## Ranked recommendations

Rank by expected effect on errors 1-4 (1 step tails, 2 per-voltage offsets, 3 noise, 4 spikes).

### R1. Replace the "hysteresis + fading allowance" with a linear multi-branch absorption model (errors 1, 2)

Why: a fading allowance is a guess. A bank of RC branches fades by itself, in both directions, for any step size and any history. Superposition gives the right tail after a second step that arrives before the first has settled.

Model (Dow 1958; Kundert; Iorga 2000). Each branch k is a series R_k C_k in parallel with the main C.

    dv_k/dt = (v_C - v_k) / tau_k,   tau_k = R_k C_k
    i_abs(t) = sum_k C_k * dv_k/dt = sum_k g_k * (v_C - v_k),   g_k = C_k / tau_k
    i_total  = C_inf * dv_C/dt + i_abs + i_leak(V),   C_inf = C - sum_k C_k

Step response of the sum: I(t) = dV * sum_k (C_k/tau_k) * exp(-t/tau_k). Kundert fits 6 exponentials to a 1 uF polystyrene capacitor over 40 ms to 500 s (one branch per decade or so, each C_k/C about 1e-4 to 2.7e-4).

Real law for aluminium electrolytics: not exponential, a power law (Curie-von Schweidler), I ~ t^-n, n close to 1 (Teverovsky 2023, Mukaiyama 2019 gives 0 < n < 1). With n = 1 the charge per decade of time is equal, so equal C_k on log-spaced tau_k fits it. Spacing 3x between tau values keeps the ripple of the sum small (inference).

Typical parameters:
- Absorption capacitance C_t is 15 to 25 % of nominal for aluminium electrolytics (Teverovsky 2023). For 47 uF: sum C_k about 7 to 12 uF.
- Start values (inference): tau = 0.3, 1, 3, 10, 30, 100, 300 s; C_k = 1.5 uF each (sum 10.5 uF).
- Sanity check (inference): dV = 3 V, C_k = 1.5 uF, tau = 10 s gives 450 nA at t=0 from that branch alone, the same size as the measured 250-400 nA tails.
- Specified leakage DCL = 0.002 uA/(uF*V) * C * V_rated for aluminium (Teverovsky). 47 uF at 15 V: about 1.4 uA after 5 min, and it is mostly absorption.
- Absorption (depolarisation) current is 5 to 10 times below the leakage (polarisation) current (Teverovsky). So the UP direction should carry a larger tail than DOWN. The measured data is the opposite (-250..-400 nA down, +75..+150 nA up). This means the asymmetry is probably baseline error from the zero table (see R2), not the capacitor (inference). Do not fit up and down separately until R2 is done.

Fit from step data (inference, standard linear least squares):
1. Fix the tau grid. Compute states v_k(t) offline by running the filter on the measured V(t).
2. The observed current is linear in the unknowns: i_obs(t) = g(V_j(t)) + sum_k C_k * (v_C - v_k)/tau_k + C_inf * dv_C/dt, where g is the piecewise-linear zero table.
3. Solve non-negative least squares for C_k, C_inf and the table points together (R2). Use steps of several sizes, both directions, with log-spaced samples after each step.
4. If tau > 100 s does not fit in the 5-minute test limit, fix C_k for tau 100 and 300 s from one long soak run at the wrap-up, or merge them into one 100 s branch and accept a small tail.
5. Check linearity: tail amplitude per volt of step must be the same for 1 V and 5 V steps. If not, make C_k a function of V (a gain table on the branch drive).

Real-time implementation (fixed point, no divide):
- Update at a decimated rate, Ts = 10 ms (100 Hz) is enough, the shortest tau is 0.3 s.
- a_k = 1 - exp(-Ts/tau_k) as a Q0.32 constant; v_k += a_k * (v_C - v_k) in int64 with the state in Q(mV).32. 300 s gives a = 3.3e-5, so a 32-bit state would stall on truncation. 64-bit state avoids it.
- i_abs = sum g_k * (v_C - v_k), g_k precomputed in nA per mV.
- Drive it with the measured output voltage (ADC readback, low-pass filtered), not the commanded voltage. The LDO and the 47 uF follow the real voltage, not the command (inference).
- Seven multiply-adds at 100 Hz. No cache or divide issue on V5F.
- Initialise v_k = v_C at power-on only if the capacitor was at rest for hours. Otherwise start from the saved state or accept a tail after boot.
- This is an IIR bank with one real pole per branch (a first-order exponential smoother for each). No source found that does it in fixed point; this is the standard exponential-smoother form (inference).

### R2. Rebuild the zero table together with the model (error 2)

Why: the 51-point table was recorded while the capacitor was still relaxing from the previous point. Each point carries the tail of the one before, so the table holds history, not the board's own draw. This also explains "up high, down low".

Method (inference, consistent with Keithley "measure the offset at the voltage you will use", see S5):
- Record the table as a staircase up then down, with the model running. Store g(V_j) = mean(i_meas - i_abs_model - C_inf dv/dt) over the late part of each dwell. Iterate model fit and table until they stop moving (2 to 3 passes).
- Or do the joint least squares of R1 in one go.
- Check by hysteresis: up-scan and down-scan table values must agree within 5 nA after the model. A remaining gap means the model is missing a slow branch or a V-dependent leakage state.
- Save the table with a note of the temperature. Keithley notes offsets move with temperature (500 aA/degC on its pico range, S5); the board's own draw will too (inference).
- Add a "table valid" age: if the output sat at one voltage for more than 5 min (all branches relaxed), a one-shot re-zero at that voltage with output open is the cleanest correction, as in the Keithley zero check (R6).

### R3. Averaging time from the measured Allan deviation, and an honest display (error 3)

Facts:
- White noise falls as 1/sqrt(N). With flicker or drift the Allan deviation flattens, and more averaging only adds drift. For a Keithley 6430 the metrology literature puts the knee near 10 s (arXiv 2003.12669, as summarised by the search result; authors not retrieved).
- For white noise the averaging time to reach a target is T = T0 * (sigma0 / sigma_target)^2.
  Worked numbers: sigma0 = 105 nA at T0 = 0.1 s, target 5 nA: T = 0.1 * 21^2 = 44 s. At 8 nA (0.5 V): T = 0.1 * 1.6^2 = 0.26 s for 5 nA.
- The noise is not white if 40,000 samples at 400 kSPS in 0.1 s still leave 105 nA (inference). 400 kSPS white noise would average far lower. So the noise is low-frequency (LDO, reference, DAC, or common-mode coupling), and the Allan curve will show it.

Steps:
1. Record 5 minutes of raw 400 kSPS block means (for example 1 ms blocks) at 0.5, 3.3 and 15 V with nothing connected. Compute the Allan deviation. Pick the averaging time at the minimum per voltage. This is a 5-minute test per voltage.
2. Per-voltage averaging time: T(V) = min(T_floor(V), T_for_5nA). Show the value from a block mean of that length. Update each 0.1 s from a sliding window so the display stays live.
3. Honest presentation: round the shown digits to the resolution the window gives, about 2 * sigma_mean. Do not show digits below the noise. Show "0" or the resolution step when |mean| < that. This is what a picoammeter does by sensitivity and filter (Keithley handbook, S5).
4. Keithley-style filters (not retrieved, verify in the 2400/6430 manual): moving or repeating average of N readings, plus an "advanced" filter with a noise window. When a new reading leaves the window, the filter restarts. This is the right behaviour for steps: a large change restarts the average (fast response), a small change keeps averaging.
5. Block-median or trimmed mean of the 1 ms blocks instead of a plain mean removes the relay and LDO spikes of error 4 from the average without blanking (inference).
6. Keithley/Keysight integrate in whole power-line cycles (NPLC) to reject mains hum (Keysight DMM training material, S7). Here: make the window a multiple of 20 ms (50 Hz) and 16.7 ms (60 Hz), so 100 ms is already a multiple of 50 Hz but not 60 Hz. 100 ms for 50 Hz mains, 200 ms for both (inference).

### R4. Find where the voltage-proportional noise comes from (error 3)

Noise sd goes from 8 nA at 0.5 V to 105 nA at 15 V: roughly 7 nA per volt (inference). Candidates (all inference, none retrieved):
- Output ripple or noise of the LDO times the 47 uF: i = C dv/dt. 105 nA with 47 uF is only 2 mV/s of rms slope, so a few uV of noise at a few Hz is enough.
- Shunt common-mode: INA240 common-mode rejection error appears as a current error of CMRR * V_cm / R_shunt. 1 uV/V at 15 V over 200 Ohm is 75 nA of static offset, and any ripple or noise on the output rail passes through at the same ratio. This also explains part of the per-voltage offsets of error 2, so the table should hold it (check the INA240 datasheet CMRR figure, not retrieved).
- Noise on the shared reference or DAC that scales with the set voltage.

Test (read only on the data path, 5 minutes): capture the raw current samples and the output voltage ADC channel at 15 V simultaneously and check the coherence. If the current noise tracks the voltage noise, then a digital correction i_corr = k * v_filtered (and C_total * dv/dt on the filtered voltage) cancels it. Remove from the current: the C dV/dt term of the capacitor model, using the measured voltage, already does the part that comes from the 47 uF.

### R5. Event handling: blank, hold, model (error 4)

What the instruments do:
- Keithley 7001/7002 switching mainframes pick a relay settling time automatically for each card, the slowest card sets it, and extra delay can be added in 1 ms steps (7001 spec, S9). Keithley's switching handbook states that a reading taken before the relay has settled is wrong, so speed is traded for accuracy (S9). Low-current paths need longer settling (Keithley app note, S9).
- Keithley 2450 has a source delay (fixed or auto) after each source change (2450 reference manual, S6). It also has a high-capacitance mode for loads of 100 nF and more, which slows the loop and removes ringing and overshoot (S6). The SMU always waits, it does not try to correct the transient.
- Keysight attributes closing transients to stray capacitance and surge current (S9).

For this instrument (inference, from the instrument practice above):
1. The firmware knows every K1 and LDO switch time. Open a blank window at the command, close it when a fast IIR of the current (about 5 ms) has stayed inside a band (for example 20 nA) for 20 ms, with a time-out.
2. During the window: hold the last good displayed value and mark the reading "settling". Keep the average and Allan buffers frozen so the spike does not enter them. Keep running the absorption model states (they follow the real voltage).
3. K1 close with a charged post-side capacitance: the charge Q = C_post * (V_out - V_post) cannot be modelled without knowing C_post. Blank it. If K1 closes with the posts empty, the transient is sub-ms; a 50 ms blank is enough to begin with (measure it).
4. LDO enable: the INA240 bias jump and the table are invalid until V_out settles and the INA state detector has decided. Hold, then release together.
5. Ramp the LDO set point instead of stepping it (slew-rate limit), so C dV/dt is small and the model stays in its linear range. Needs no hardware change.
6. A trimmed mean (R3 step 5) is the fallback for events the firmware did not announce.

### R6. Zero routine at idle (errors 1, 2)

Keithley practice: ZERO CHECK / ZERO CORRECT removes internal amplifier voltage offsets; SUPPRESS / REL removes external offset currents. The input offset current is measured with the input capped and open, after the instrument has settled for about 5 minutes (Keithley handbook, S5). Keithley's own application notes also say to measure the offset at the test voltage you will use, so fixture leakage is included (S5 and 4200-SCS app note, S5).

Do the same here: at rest, relay open, one auto-zero per voltage after 5 time constants of the longest active branch, or after the model says the absorption current is below 2 nA (a computable condition: i_abs from R1 < 2 nA). Store the result as an extra scalar offset on top of the table with its age.

### R7. Hardware options, only if allowed by the deadline rule (inference, low priority)

Rules say only R/C value changes and common parts in hand. The 47 uF electrolytic is the cause of the tails. Lower-DA parts have far less memory: X7R about 0.6 to 1.0 % and NP0 about 0.6 % (search summary of a DA overview, S3), polystyrene 1e-3 and lower (Kundert). Replacing the electrolytic with a smaller capacitor of a low-DA type, if the LDO stays stable, would shrink the tail by about 20 times. Check LDO stability and the ESR zero before any change. Otherwise keep the electrolytic and use R1.

## Order of work

1. Joint fit of table and branches from a staircase up/down record (R1 + R2). Largest effect on errors 1 and 2.
2. Allan record at 0.5, 3.3, 15 V and the voltage/current coherence test (R3 + R4). 5 minutes each.
3. Event blanking and trimmed mean (R5).
4. Display rounding and window (R3).
5. Idle auto-zero with model-based condition (R6).

## Sources

S1. P. C. Dow, "An analysis of certain errors in electronic differential analyzers, II: capacitor dielectric absorption", IRE Trans. Electronic Computers EC-7, March 1958. Not fetched, cited in S2.
S2. K. Kundert, "Modeling Dielectric Absorption in Capacitors", The Designer's Guide Community (year not shown in the file). https://www.designers-guide.org/Modeling/da.pdf (fetched and read: Dow method, 6-branch fit, Table 1, Cole-Cole model).
S3. Dielectric absorption overview (voltage recovery, IEC 60384-1 15-minute test, ceramic DA figures). https://en.wikipedia.org/wiki/Dielectric_absorption
S4. C. Iorga, "Compartmental analysis of dielectric absorption in capacitors", IEEE Trans. Dielectrics and Electrical Insulation 7(2), 2000, pp. 187-192. Cited in S2, not fetched.
S4b. D. Mukaiyama, M. Yamamoto, "Dielectric Characteristics Analysis of Aluminum Electrolytic Capacitors Based on Linear Response Function", J. Electrochem. Soc. 166, E554, 2019. https://iopscience.iop.org/article/10.1149/2.0551916jes (power law I ~ t^-n, 0<n<1; Arrhenius time constants; no voltage or polarity dependence).
S4c. A. Teverovsky, "Degradation of Aluminum and Tantalum Wet Electrolytic Capacitors during High Temperature Storage", PCNS 2023. https://ntrs.nasa.gov/citations/20230008869 (read: Curie-von Schweidler n close to 1, DCL = 0.002 uA/(uF*V), absorption capacitance 15 to 25 %, depolarisation 5 to 10 times below leakage).
S5. Keithley/Tektronix, "Making Precision Low Current and High Resistance Measurements" e-handbook. https://xdevs.com/doc/Keithley/LowCurrentHiResistance_EHandbook.pdf (read: zero check, zero correct, suppress/rel, input offset current, capped input and 5 minute wait, dielectric absorption, settling 4 to 5 time constants). Also Keithley Low Level Measurements Handbook 7th ed. https://xdevs.com/doc/Keithley/LowLevelHandbook_7Ed.pdf (listed, section 4.2.1 on capacitor dielectric absorption, not read). And Tektronix, "Optimizing low current measurements, 4200-SCS". https://www.tek.com/en/documents/application-note/optimizing-low-current-measurements-model-4200-scs-semiconductor-character
S6. Keithley Model 2450 Reference Manual, Rev B 2013: high-capacitance mode (100 nF and up), source delay. https://www.manualslib.com/manual/1322979/Keithley-2450.html ; Tektronix, "Leakage Current and Insulation Resistance Measurements". https://www.tek.com/en/document/application-note/leakage-current-and-insulation-resistance-measurements
S7. Keysight, "How to Enable Low Current Measurement" (B2900A, minimum 10 nA range with auto range, floating low terminal). https://www.keysight.com/dk/en/assets/9921-02294/training-materials/HowToEnableLowCurrentMeasurement.pdf ; Keysight, "Adjusting NPLC and aperture". https://www.keysight.com.cn/cn/zh/lib/resources/training-materials/adjusting-nplc-and-aperture-to-make-high-speed-measurements.html (DMM material, whole power-line cycles).
S8. "From Counting Electrons to Calibrating Ammeters: Improved Methodologies for Traceable Measurements of Small Electric Currents", arXiv 2003.12669 (authors not retrieved; Allan deviation of a 6430, knee near 10 s). https://arxiv.org/pdf/2003.12669 ; arXiv 1808.09217 (ionisation-chamber ammeter drift, 1/f floor). https://arxiv.org/pdf/1808.09217
S9. Keithley 7001 spec https://xdevs.com/doc/Keithley/7001/7001RevC_DocSpec.pdf ; Tektronix switching handbook https://tek.com.cn/documents/product-article/switching-handbook ; Keysight B2200A low-leakage switch brochure https://www.keysight.com/at/de/assets/7018-01460/brochures/5989-5761.pdf (settling, break-before-make, guarded paths).
S10. Patents on analog DA compensation (precharge cycle, compensation capacitor): US 5519328 https://patents.google.com/patent/US5519328 ; US 6294945 https://patents.google.com/patent/US6294945 . No source found for a fixed-point IIR implementation; R1 is the standard exponential-smoother form.

## Not found

- A paper that fits multi-RC branches to an aluminium electrolytic step response with voltage and direction dependence. S4b and S4c give the power law and magnitudes only.
- Keysight or Keithley text on electrolytic capacitors on the output. The only related statements are the high-capacitance mode (S6) and the dielectric-absorption warnings (S5).
- The Keithley filter manual text (S5 item 4 is from memory).

STATUS: DONE
