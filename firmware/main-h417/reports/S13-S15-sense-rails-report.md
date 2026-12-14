# S13 remote sense and S15 rail monitors: firmware report

Date 2026-12-14. Branch `s13-work` (clone `pa-s13`). Built, not flashed, not benched.
Build: both cores SUCCESS, `fw_rules: clean`, `Memory: PASS, both cores`, no warnings.
V5F after this work: ITCM 71 304 B (54.4 %, was about 67.6 KB, so about +3.7 KB), DTCM 107 460 B (41.1 %, state variables only, no buffer), flash image 71 984 B (27.5 %).
Code is in ITCM: the linker script has no flash code section. Cold code (console handlers, begin, verify) is marked `PA_COLD` (`include/pa_cold.h`, section `.text.cold`); one linker line sends it to flash once the I-cache is on (MEMORY_MAP rule 2). Not done here: the script is shared.

## Design

### F15 remote sense (`src/board/Sense.*`, `Ads1115` stream, `Setpoints` trim)
- `Ads1115::streamStart()`: AIN0 SENSE_DIV in continuous mode, 128 SPS. Each conversion pulses `RDY_AD` (PA9, falling edge, existing EXTI15_8 handler); `task()` reads Conversion once per edge (I2C4 DMA, no wait). Samples land in `uv(0)` / `ageMs(0)`.
- Any `scan()` (SelfTest, discharge, `ads`) works while streaming: the stream writes power-down, waits 10 ms (`CFG_ADS_STOP_MS`), the scan runs, the stream restarts by itself. `busy()` is false while only the stream runs, so the other modules are unchanged.
- No RDY edge for 50 ms: stream dropped, `streamLost()` counts it.
- `Setpoints::vsetTrim(codes)` adds a trim to the console code. `vsetRaw` keeps the user code; target = user + trim (0 stays 0). `vsetNow0` clears the trim. The ramp (1 V/ms, current-limit aware) carries trim steps. `Ovp::targetMv()` sees the trimmed target.
- Loop (`Sense::task`, off by default, `sense 0|1`): active only with EN_COS on, K1 closed, setpoint at least 0.5 V. Every 46 ms, with a sample taken at least 46 ms after the last VSET change (settling of the 100 nF taps) and with the ramp finished: error = setpoint - SENSE+. Step = 50 % of the error (rounded away from zero), deadband 1 mV, trim limit +-`CFG_SENSE_MAX_DROP_V` (1 V).
- OVP: trim never above OVP limit - 500 mV - setpoint. No raise while the fresh OUT+ reading is within 500 mV of the limit.
- Fallback to local (trim 0, fault 42 warn, one line on the console): error beyond +-1 V (leads open or drop over max: checked before any trim, so a lead that opens never raises the output), pin at full scale, stream lost or stale over 100 ms. Retry after 2 s once the error is plausible again.
- Lead drop: every 1 s a scan of AIN0, AIN1, AIN2 (a short pause of the stream). Status shows lead drop = OUT_DIV - SENSE_DIV (positive lead) and AIN2 SENSE- (return lead drop, mV at the pin).
- Console: `sense [0|1]` prints mode (off, idle, remote, local), load (SENSE+) V, set V, trim V, max, lead drop, return, steps, falls.

### F17 RailMon (`src/board/RailMon.*`)
- PSU_VMON PA6 on ADC2 (ADC_IN6), 12 bit, VREFP on +2.5_VREF, 239.5 cycles, HCLK/2 (same clock setting as PumpMon, written the same way). Calibration, then one software-started conversion every 10 ms; start and EOC checked once per `task()` pass. No DMA: one value per 10 ms does not need it.
- 24 V in = pin x 12.0 (83326 ppm). `PSU_OK` PE1, `USB_DET` PE2, `PD_OK` PF14 read as plain inputs.
- `rails`: 24 V in, TPC51701 reading beside it, the three levels.
- Feeds `Protect` (SUPPLY_DROP): when the TPC51701 input reading is missing or older than 100 ms, the PA6 reading stands in for the 17 V low check. Nothing else changed there.
- Cross-check: PA6 and TPC51701 IN4 further apart than 1 V for 0.5 s above 5 V in: fault 43 warn (arg 2). ADC2 calibration failure at boot: fault 43 arg 1, rung FAIL (Degraded).
- Ladder rung `rail mon` appended last (requires Setpoints, which holds the reference).

## Constants (`include/board_config.h`, block "S13 remote sense")
| Constant | Value | Mark |
|---|---|---|
| CFG_ADS_DR_STREAM | 4 (128 SPS) | [V] DS config register |
| CFG_ADS_STREAM_CFG | AIN0, PGA +-2.048 V, 128 SPS, continuous (0x4480) | [V] |
| CFG_ADS_STOP_MS | 10 | [I] one conversion 7.8 ms + margin |
| CFG_ADS_STREAM_TIMEOUT_MS | 50 | [I] |
| CFG_SENSE_MAX_DROP_V | 1 | [I] limit of the trim; 1 m lead pair at 3 A is about 0.1 V |
| CFG_SENSE_PERIOD_MS | 46 (= CFG_ADS_SETTLE_MS) | [V NL] 41 k x 100 nF |
| CFG_SENSE_GAIN_PCT | 50 | [I] one-step delay of 46 ms: 50 % cannot ring |
| CFG_SENSE_DEADBAND_MV | 1 | [I] one SENSE+ LSB is 0.5 mV |
| CFG_SENSE_OVP_GUARD_MV | 500 | [I] |
| CFG_SENSE_MIN_OUT_MV | 500 | [I] |
| CFG_SENSE_MAX_AGE_MS | 100 | [I] |
| CFG_SENSE_RETRY_MS | 2000 | [I] |
| CFG_SENSE_DROP_PERIOD_MS | 1000 | [I] |
| CFG_SENSE_SAT_CODE | 32700 | [I] |
| CFG_RAILS_ADC_CH | 6 (PA6) | [V] DS pin table |
| CFG_RAILS_SMP_SHIFT | 18 (SAMPTR2 [20:18]) | [V] RM 11.3.5 |
| CFG_RAILS_PERIOD_MS | 10 | [I] |
| CFG_RAILS_DIV_PPM | 83326 | [V NL] 100 k / 9.09 k |
| CFG_RAILS_XCHECK_MV / _MS / _MIN_MV | 1000 / 500 / 5000 | [I] |
Faults: `FAULT_SENSE` 42 (warn, arg 1 leads off or drop over max, 2 ADS stream lost, 3 pin at full scale), `FAULT_RAILS` 43 (warn, arg 1 ADC2 down, 2 mismatch).

## Bench procedure
Every stage ends with `vout 0` and `k1 0`.

### S13 (24 V in, 1 A load, 1 m lead pair, sense connector, DMM)
1. 13.1 Boot. Expect `ads1115` and `rail mon` rungs OK. `ads`: AIN3 about 2.500 V. Output off.
2. 13.2 Stream. `sense 1` (output off): mode idle. Bring the output up (`iset ma 1000`, `en lmr 1`, `en cos 1`, `k1 1`, `vout 5`). `sense`: mode remote, steps count rising, no fault.
3. 13.3 Drop. Load 1 A at the load end, sense leads at the load. `sense`: lead drop equals the DMM difference OUT+ to load within 2 mV.
4. 13.4 Correction. DMM at the load. `sense 0`: load low by the drop. `sense 1`: within 2 mV of 5.000 V in under 0.5 s. Repeat at 10 V and 15 V (15 V: trim stops at the OVP guard, load may stay low; expected).
5. 13.5 Leads off. Pull SENSE+ lead with sense on. Expect `SENSE: local` line, fault 42, trim 0, output unchanged or lower (never higher). Reconnect: back to remote within about 2.5 s.
6. Concurrency. With sense on run `selftest` / `ads` / `dis`: all complete, the stream resumes.
7. Stream rate. `sense` steps and `faults` (no 42 with leads on).

### S15 (24 V in, then USB-C; no PD code here)
1. 15.1 `rails` at 21, 24, 26 V: 24 V in matches the DMM within 1 %, TPC value beside it within 1 %.
2. 15.2 PSU_OK high from about 15 V; USB_DET follows the USB-B cable; PD_OK follows USB-C (owner's F18 agent owns the PD side).
3. Supply fallback (optional): not testable without a TPC51701 fault.
Output off afterwards.

## Not verified
- Everything: no flash, no bench.
- ADS1115 behaviour: write-to-power-down while converting and the 8 us RDY pulse in continuous mode are from the datasheet only. If a scan right after the stream returns a stale value, raise `CFG_ADS_STOP_MS`.
- PA6 on ADC2 (SAMPTR2 field, shared RCC ADC clock): written by analogy with PumpMon, not run. The same net also feeds TPC51701 IN4 per the notes: confirm on the netlist.
- Correction accuracy is the SENSE_DIV divider and ADS gain, uncalibrated (S14). The setpoint is the uncalibrated VSET law: with no lead drop the loop also trims out the law's gain error.
- The loop uses SENSE+ to ground. Load return drop (AIN2) is shown, not corrected.
- Loop in current limit (CC): error grows past the max, the loop falls back to local. Expected, not tested.
- ITCM bytes added are measured by build difference with the main baseline in MEMORY_MAP, not by a clean A/B.

STATUS: DONE
