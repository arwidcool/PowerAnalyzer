# S7 firmware notes: pump monitor and the `pump 0` guard

Firmware: `firmware/main-h417`, built 2026-12-14 with `pio run -e main_v3f` (both cores). fw_rules clean, no warnings. Not flashed.

`[V]` verified in the netlist, RM, DS or by the build. `[I]` inferred. `[HW]` needs the bench.

## What changed

| File | Change |
|---|---|
| `src/board/PumpMon.h/.cpp` (new) | ADC1 on `CHR_PMP_VMON` (PC5 = ADC_IN15). Calibration and conversions run as a state machine, one step per `task()` pass |
| `src/board/OutCurrent.h/.cpp` (new) | Reads TPC51701 IN2 (`INA_IN_LOW`, the 20 mΩ shunt) every 2 ms through `Adc51701::read`, as mA |
| `src/board/ChargePump.h/.cpp` | `pumpOff()`: the console path for `pump 0`, with the guard. `pump(false)` is still unconditional. `pump` prints `CHR_PMP_VCC` and the difference from OUT+. `verify()` now says "mid" for the mid range. The `range` help lists mid |
| `src/v3f/Ladder.cpp` | Rung `pump vmon` appended (rung and fault code 15). Degraded, needs `setpoints`, 5 ms budget |
| `src/v3f/App.cpp` | `OutCurrent::task()` and `PumpMon::task()` run after `Ovp::task()`, in both the run loop and the halt loop |
| `include/board_config.h` | New S7 section, appended as ASCII. The earlier ISO-8859-1 bytes are unchanged (checked with cmp) |

## Console

- `pump` gives: `pump on (250 kHz, 15 %), range auto, CHR_PMP_VCC 18.420 V (OUT+ + 13.420 V)`. With no reading in the last 50 ms it prints `CHR_PMP_VCC no reading`. At full scale it prints `> 27.500 V`.
- `pump 0` with K1 closed gives `refused: K1 closed, 35 mA out (max 20)` or `refused: K1 closed, no current reading`.
- With K1 open, `pump 0` always works. `safe()`, `Ladder::safeState()` and the OVP path call `pump(false)` directly, with no guard.

## The MCU ADC reference: 2.5 V, not 3.3 V

- **VREFP is wired to `+2.5_VREF`, not to VDD33A.** On the QFN128, pin 31 is VSSA, pin 32 is VREFP and pin 33 is VDD33A (DS pin table) [V]. In the netlist, U19.32 is on `+2.5_VREF` and U19.33 is on `+3.3V` [V NL 2026-12-13]. The brief expected VDDA, so this is a correction.
- So ADC1's full scale is the ADR3425 2.5 V. DS Table 3-48 allows VREFP from 2.4 to 3.6 V [V]. The input range is 0 to VREFP when VREFP < VDDIO [V DS 3.3.30].
- Rail full scale is 2.5 V / 0.090909 = 27.5 V. The highest expected value is about 15.56 V (VLDO ceiling) + 10.7 V = 26.3 V. That is 2.39 V at the pin, so there is headroom [I].
- VREFP is only valid while `EN_VREF` is high, so the rung depends on `setpoints`.

## Register choices

| Register / field | Value | Source |
|---|---|---|
| Pin | PC5 = ADC_IN15, QFN128 pin 44, `CHR_PMP_VMON` on U19.44 | DS pin table and ADC pin-function table [V]; NL [V] |
| Divider | 100 k top, 10 k bottom, no capacitor on `CHR_PMP_VMON` | NL: the net is only the two resistors and the MCU pin [V] |
| Which ADC | ADC1 (IN0..IN15 are on both ADCs; ADC2 is left free) | RM 11.1, 11.2.1 [V] |
| RCC_CFGR0.ADCSRC (bit 31) | 0 = HCLK | RM 3.4.2 [V] |
| RCC_CFGR0.ADCPRE[15:14] | 00 = HCLK / 2 | RM 3.4.2 [V]; SDK `RCC_ADCHCLKCLKAsSourceConfig` [V] |
| RCC_CFGR0.PPRE2[13:11] | Read only, must be 0xx (no divide). `begin()` FAILs if bit 13 is set | RM 3.4.2. PPRE2 is shared with TIM1/8/9/10, so it is not written. SystemInit clears it [V SDK system_ch32h417.c] |
| ADCCLK | 100 MHz / 2 = 50 MHz, inside 14 to 80 MHz (static_assert) | DS Table 3-48 [V]. HCLK = 100 MHz is checked by the clock rung |
| RCC_HB2PCENR.ADC1EN | 1 | RM 3.4 [V] |
| GPIO | PC5 analog input (GPIO_Mode_AIN) | [V] |
| ADC_CTLR1 | 0: independent, PGA x1, BUFEN 0, no scan, no interrupts | RM 11.3.2 [V]. Calibration needs gain x1 (RM 11.2.2) [V]. Buffer off: the 9.09 k source is under R_AIN max 50 k (DS Table 3-48) [V] |
| ADC_SAMPTR1.SMP15 | 111 = 239.5 cycles = 4.79 µs | RM 11.3.4 [V]. The DS 3.3.30 R_AIN formula gives about 108 k max at that time, with 9.09 k actual [I, arithmetic] |
| ADC_AUX.ADC_SMP_SEL15 | 0 (111 means 239.5, not 5.5) | RM 11.3.15 [V] |
| ADC_SAMPTR1[29:27] | 111 | **Ambiguous:** the RM marks [31:24] reserved, but the WCH SDK `ADC_StartCalibration` writes `SAMPTR1 \|= 7<<27` before CAL. Read as the calibration sample time; RM 11.2.2 asks for at least 1 µs. Copied from the SDK [I] |
| ADC_RSQR1.L | 0 = one conversion | RM 11.3.9 [V] |
| ADC_RSQR3.SQ1 | 15 | RM 11.3.11 [V] |
| ADC_CTLR2.ADC_LP (bit 7) | 1 = low power, for sampling under 2 MHz | RM 11.3.3, 11.2.9 [V] |
| ADC_CTLR2.CAL_AUTO (bit 6) | 1 = results have the calibration offset taken off | RM 11.3.3 [V] |
| ADC_CTLR2.CAL_VOL[5:4] | 00 = 0.3 x Vref (the RM recommends it) | RM 11.3.3 [V] |
| ADC_CTLR2.EXTTRIG + EXTSEL | 1, 111 = SWSTART | RM 11.3.3, Table 11-1 [V]. The SDK `ADC_SoftwareStartConvCmd` sets EXTTRIG together with SWSTART [V] |
| ADC_CTLR2.ADON | Written 0 while configuring, then 1 (power on) | RM 11.2.2 [V] |
| Calibration | tSTAB 2 µs (DS: 1 µs, plus the RM's "ADON at least 2 ADCCLK"), then RSTCAL=1, poll until clear, then CAL=1, poll until clear, then read RDATAR (holds the calibration code) | RM 11.2.2 [V]. Each poll happens once per `task()` pass, with a 1 ms timeout per step (DS tCAL is 2 µs at 14 MHz) |
| Conversion | Write 0 to STATR.EOC, set CTLR2.SWSTART, then in a later pass read EOC and RDATAR[11:0] (right aligned). 100 µs timeout (tCONV is 5.04 µs). One conversion every 10 ms | RM 11.3.1, 11.3.3, 11.3.14 [V] |
| Retrigger safety | Every CTLR2 write changes some other bit (RSTCAL, CAL or SWSTART), so rewriting ADON=1 does not start a stray conversion | RM 11.3.3 ADON note [V] |

### RM gaps and conflicts

1. **CTLR2 reset value.** Table 11-5 gives the CTLR2 reset value as 0x00000000, but the bit table lists ADC_LP and CAL_AUTO as reset 1. The firmware writes both bits, so the default does not matter.
2. **SAMPTR1[29:27]** is undocumented (see above). It is written the way the vendor SDK writes it.
3. **ADCCLK formula.** RM 3.4.2 describes ADCPRE and PPRE2 in confusing terms. The SDK states `ADCCLK = HCLK / PPRE2 / ADCPRE`, and `RCC_GetClocksFreq` computes it the same way. That formula is used here [I from SDK, consistent with the RM].
4. **Which channel's sample time calibration uses** is not stated. SMP15 is set to 239.5 cycles, and SQ1 is IN15, before CAL [I].

## The `pump 0` guard

- Current source: TPC51701 IN2 = `INA_IN_LOW` = the 20 mΩ shunt (CURRENT-SPEC section 3: the net names follow gain, so they read backwards) [V CS]. The 20 mΩ has no bypass FET, so it carries the whole output current in every range [V TEST-PLAN hazard 1, CS section 3].
- Scaling: I = (V_IN2 − 50.08 mV) / 0.4 V/A. One LSB is 38.1 µV, or 0.095 mA. 20 mA is about 210 codes above the pedestal [I, arithmetic]. A reading under the pedestal counts as 0 mA.
- Error, uncalibrated: INA240 offset (±25 µV x 20 = ±0.5 mV, about 1.25 mA) plus the pedestal tolerance from the resistor ratio. Estimated at a few mA [I]. **[HW]**: run `adc 2` with no load and check that it reads about 50.08 mV.
- Interleaving with OVP: `OutCurrent::task()` runs after `Ovp::task()`. It requests a read only when the TPC51701 is idle, no request of its own is open, and 2 ms have passed. A due OVP sample (every 100 µs) therefore always gets the converter first. At most one IN2 read (about 3 frames with the channel switch) sits between two OVP samples, once every 20 OVP periods [I]. **[HW]**: `ovp` sample count should still grow at about 10 k/s with the LDO on.
- Fail-safe: with K1 closed, a missing reading (TPC51701 down, read-back errors, or older than 10 ms) refuses `pump 0`. With K1 open there is no load path, so `pump 0` is always allowed [I].

## Open for the bench

- [HW] 7.3: run `pump` with the pump on. Expect `CHR_PMP_VCC` = VLDO + 8.6 to 10.7 V. Compare against a DMM on `CHR_PMP_VCC`. The printed "OUT+ +" figure is CHR_PMP_VCC − OUT+, which is not VLDO: VLDO = OUT+ + I x the shunts in circuit.
- [HW] The boot line for the `pump vmon` rung shows the calibration code and the first reading. With the pump off and the LDO off, expect near 0 V [I].
- [HW] 7.10: with K1 closed, a 50 Ω load and the pump on, `pump 0` must be refused. With 1 kΩ at 5 V (5 mA) it must be accepted.
- [I] ADC accuracy: 12 bit on the 2.5 V reference is 0.61 mV per code at the pin, or 6.7 mV on the rail. Divider resistor tolerance is not calibrated out.

STATUS: DONE
