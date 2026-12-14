# S5 firmware notes: OUT+ buffer self-test and OVP window

Written 2026-12-13. Build only, nothing flashed. `pio run -e main_v3f` (which also builds `main_v5f`) passes, `fw_rules: clean`, no compiler warnings.

Marks: **[V]** read from the netlist, a datasheet, the RM or the SDK. **[I]** inferred or calculated. **[HW]** needs a board measurement.

Netlist: `firmware/main-h417/DATA/Netlist_MainBoard_V1.0_2026-12-13.tel` (NL).

## 1. What was added

| Module (src/board) | Rung (appended) | Crit | Commands |
|---|---|---|---|
| `I2c4` I2C bus driver, DMA | `i2c4` | Degraded | `i2c` |
| `Ads1115` | `ads1115` | Degraded | `ads` |
| `Adc51701` single reads | `tpc51701` | Degraded | `adc <ch>` |
| `SelfTest` | `self-test` | Degraded | `cal 0\|1`, `selftest` |
| `Ovp` | `ovp` | Degraded | `ovp [V]` |

Degraded, not Critical: a dead ADS1115 or TPC51701 must not stop S1 to S4 work. Without them `en cos 1` is refused.

Other changes:

- `SourceEnable`: `en cos 1` runs the self-test before EN_COS goes high (section 3). `en cos 0` unchanged, except it cancels an enable still in its self-test.
- `Setpoints`: one read-only accessor, `vsetTargetCode()`. vout, vset, iset, ramp and `CFG_VOUT_MAX_MV` unchanged.
- `Ladder.cpp`: five rungs appended; `safeState()` also opens the cal switch and K1.
- `App.cpp`: five console tables (now 12 of `CFG_CONSOLE_TABLES_MAX` 12, the table is full) and five tasks.
- `board_faults.h`: `FAULT_OVP` 33, `FAULT_SELFTEST` 34.
- `board_config.h`: one appended section "S5" (ASCII only, file stays ISO-8859-1).

## 2. Console commands

| Command | Does | Prints |
|---|---|---|
| `i2c` | bus state, then an address probe (START, address, STOP) of 0x48 and 0x50 | `I2C4 idle transfers n errors n NACK n timeouts n`, then `0x48 ADS1115 ACK`, `0x50 EEPROM ACK` (or `no ACK`) |
| `ads` | single-shot conversion of AIN0 to AIN3 | one line per channel: tap volts; AIN0 and AIN1 also as SENSE+ and OUT+ (x 8); then `SENSE_DIV - OUT_DIV x.xxx %` and the RDY miss count |
| `adc <0..7>` | one TPC51701 reading, CFG read back checked | `IN3 LDO_VOLT code n  v V  OUT+ v V`; IN4 adds `24 V in`; on a bad read-back `no reading: CFG read back 0x.., want 0x..` |
| `cal [0\|1]` | CAL_VOLT_MOS: photo-MOS across OUT+ and SENSE+ | `CAL_VOLT_MOS high (OUT+ to SENSE+ closed)` / `low (open)`; refused while a self-test runs |
| `selftest` | cal 1, 46 ms settle, AIN0 vs AIN1, cal back | `selftest PASS SENSE+ v V OUT+ v V diff v V limit v V`. A FAIL with the LDO on also shuts down (below) |
| `ovp [V]` | sets the limit, 0.100 to 16.000 V | `OVP limit v V, window setpoint + 0.500 V + 3 %, OUT+ v V, trips n` |
| `en cos 1` | interlocks as before, then the self-test | `self-test first, LDO on if it passes`, later `LDO on at VSET 0, checking the OUT+ buffer` and `self-test PASS, LDO on`, or `refused: ...` |

Asynchronous replies (`ads`, `adc`, `selftest`, `i2c` probe, `en cos 1`) print from `task()` a few ms after the command.

Trip messages:

- `OVP TRIP: OUT+ over limit, v V, limit v V. EN_COS low, K1 open, VSET 0`
- `OVP TRIP: setpoint over limit, ...` (5.6: `ovp 6` then `vout 7` trips at once, before the output moves)
- `OVP TRIP: OUT+ over setpoint window, ...`
- with the LDO off: `..., EN_COS low, EN_LMR low, K1 open, VSET 0` (shorted pass element)
- `SELF-TEST FAIL: SENSE+ v V, OUT+ v V. EN_COS low, K1 open, VSET 0`

## 3. Self-test and the `en cos 1` path

CS 3aa: a dead OUT+ buffer makes the CV loop, the ADS1115 and the TPC51701 all read 0 while OUT+ runs to the LDO ceiling. The only independent path is SENSE+_BUF. The photo-MOS bridges OUT+ and SENSE+ [V NL: GAQY221S pin 3 `OUT+`, pin 4 `SENSE+`, LED anode via 300 R to `CAL_VOLT_MOS` PD3, cathode GND].

Test: close the photo-MOS, wait `CFG_ADS_SETTLE_MS` 46 ms, read AIN0 (`SENSE_DIV`) and AIN1 (`OUT_DIV`), pass if |a - b| <= max(0.5 % of the larger, 2.5 mV at the tap = 20 mV at OUT+). The cal switch goes back to its console state.

`en cos 1` after the old interlocks (buck on, PG_LMR, ISET set, VSET 0):

1. **Phase A**, LDO off: test. FAIL: refused, EN_COS never goes high, FAULT_SELFTEST.
2. **Phase B**, A passed: EN_COS high at VSET 0 (interlocks re-checked), cal still closed, test again after 46 ms. A dead buffer shows here: the loop drives OUT+ up, SENSE+ follows through the photo-MOS, OUT_DIV stays at 0. FAIL: EN_COS low, VSET 0, K1 open, FAULT_SELFTEST.

Phase A alone cannot see a dead buffer (both read 0 with the LDO off) [I]; it proves the ADS path before the LDO turns on. "Refuse to enable on fail" is met by A; the buffer itself is proved by B, with K1 open.

While the LDO is on the test re-runs every `CFG_SELFTEST_PERIOD_MS` 10 s (CS 3aa "at startup and periodically"), same action on FAIL. Also refused: `en cos 1` with the ADS1115 or TPC51701 down.

## 4. OVP window

CS 3g: firmware window plus K1, no hardware OVP. While EN_LMR is high, `Ovp::task()` reads `LDO_VOLT` (TPC51701 IN3) every 100 us when SPI2 is free:

- LDO on: trip if OUT+ > limit, or OUT+ > envelope + 0.5 V + 3 %. The envelope follows the VSET code in the DAC8551 up at once and decays at 50 mV/ms, under the 72.5 V/s no-load fall (MAN 4.10), so a ramp down does not trip [I].
- LDO on: trip at once if the VSET target is over the limit ("refuses or trips", 5.6).
- LDO off, buck on: trip if OUT+ > limit; EN_LMR goes low too.
- 2 samples in a row over (`CFG_OVP_TRIP_COUNT`); 8 failed reads in a row with the LDO on also trip.
- Trip: EN_COS low, VSET 0 (no ramp, EN_COS already low), RELAY_CTRL low, FAULT_OVP (arg mV). Re-enable with `en cos 1`.
- `RELAY_CTRL` (PD9) is driven low by the `ovp` rung until the Relay module (F11) owns it. Nothing in this build can close K1.

Uncalibrated: the window uses the Setpoints vout law (0.159824, 8.501 mV) and the nominal 0.153976 divider. Margins assume S4's +-0.15 V. Revisit after S14.

## 5. Register, DMA and interrupt choices

| Item | Choice | Source |
|---|---|---|
| I2C instance | I2C4, SCL PD12 AF4, SDA PD13 AF4, AF open drain | DS pin table (I2C4_SCL PD12(AF4), I2C4_SDA PD13(AF4)) [V]; NL: `SCL` MCU pin 73, `SDA` pin 74, 2.2 k pull-ups [V] |
| I2C4 clock | `RCC_HB2Periph_I2C4`, base 0x40014000 | RM 3.4.8 RCC_HB2PCENR bit 15; RM Table 21-4 [V] |
| I2C timing | FREQ = min(HCLK MHz, 60) = 60; CKCFGR F/S=1, DUTY=0, CCR=84 -> 396.8 kHz; TRISE=31 | RM 21.12.2 (FREQ 4..60), 21.12.8, 21.12.9 [V]. FREQ clamp and CCR from the real HCLK follow WCH's own `I2C_Init()` in the SDK [V]. TRISE from 100 MHz x 300 ns + 1 [I] (SDK would use 19) |
| I2C master sequence | EVT5 SB: address; EVT6 ADDR: arm DMA then read STAR2; write ends on BTF (event IRQ); read uses LAST + ACK, ends on RX DMA complete then STOP | RM 21.3 (fig 21-4, 21-5), 21.9, 21.12.2 LAST [V] |
| I2C errors | AF/BERR/ARLO/OVR/TIMEOUT in the error IRQ: write 0 to clear, STOP (not after ARLO) | RM 21.5, 21.12.6 [V] |
| I2C hang | task() resets the peripheral (SWRST) after `CFG_I2C_TIMEOUT_MS` 5 ms | RM 21.12.1 [V] |
| I2C DMA | DMA1 ch5 = I2C4_TX request 79, ch6 = I2C4_RX request 80; byte, memory increment; RX TC + TE interrupt | RM Table 10-2 (p.180-181) [V]; ch1-4 already used (console, SPI2) |
| I2C IRQs | `I2C4_EV_IRQHandler` (IRQ 80), `I2C4_ER_IRQHandler` (81), `DMA1_Channel6_IRQHandler` | RM 4 vector table [V], SDK startup_ch32h417_v3f.S [V] |
| ADS1115 ready | `RDY_AD` PA9, EXTI line 9 falling, `EXTI15_8_IRQHandler`, AFIO EXTICR2 port A | NL: `RDY_AD` = ADS1115 pin 2 + 10 k pull-up [V]; SDK `GPIO_EXTILineConfig` [V] |
| TPC51701 bus | `Spi2::start` with its own Device: CS = `ADC_CONVERSION` (PB12), CPOL 0 CPHA 0, 15 MHz max -> 12.5 MHz | TPC51701 ds p9 (tSCK >= tDSDO + 2 ns), p15 (DIN on rising, SDO on falling) [V]. 12.5 MHz chosen for margin [I] |
| TPC51701 frame | 32 bits: 16 data + 14 CFG read-back + 2 floating; CFG written in the first 14 bits | ds p13-15 "Read/Write after conversion", CFG readback [V] |

No new timer. CNV pulses are the SPI2 chip-select edges done by `Spi2`. Hardware-timed CNV on TIM9_CH3 stays F14.

## 6. Values taken from datasheets and the netlist

| Value | Firmware | Source |
|---|---|---|
| ADS1115 address 0x48 | `CFG_ADS_ADDR` | NL: ADS1115 pin 1 ADDR on GND [V]; DS Table 7-2 GND = 1001000b [V] |
| ADS1115 pinout AIN0 `SENSE_DIV`, AIN1 `OUT_DIV`, AIN2 via 4.7 k from `SENSE-`, AIN3 `+2.5_VREF`, VDD +3.3V | channel table | NL [V], DS fig 4-2 DGS pinout [V] |
| Config: OS, MUX 100b+ch, PGA, MODE 1, DR 111 (860 SPS), COMP_POL 0, COMP_QUE 00 | `CFG_ADS_CFG_SINGLE` 0x81E0 | DS Table 8-3 [V] |
| RDY mode: Lo_thresh MSB 0, Hi_thresh MSB 1; single-shot: pin low at end of conversion | 0x0000 / 0x8000 | DS 7.3.8, 8.1.4 [V] |
| FSR +-2.048 V (62.5 uV) AIN0-2, +-4.096 V (125 uV) AIN3 | `CFG_ADS_PGA_*` | DS Table 7-1 [V]; 16.236 V x 0.125 = 2.03 V < 2.048 V [I] |
| Conversion 1/860 s, data rate +-10 %, 25 us power-up | `CFG_ADS_CONV_TIMEOUT_MS` 3 | DS 7.3.6, EC table, 7.4.2.1 [V] |
| Fast mode 400 kHz max | `CFG_I2C_HZ` | DS 5.6 [V] |
| 46 ms settle on the ADS taps | `CFG_ADS_SETTLE_MS` | CS 3aa (41 k x 100 nF, 45.6 ms to 1 LSB) [V] |
| Divider 1/8: 7 x 47 k over 47 k on both `OUT_DIV` (from OUT+_BUF) and `SENSE_DIV` (from SENSE+_BUF) | `CFG_DIV_OUT_PPM` 125000 | NL [V] |
| BL24C32 EEPROM at 0x50 on the same bus | `CFG_EEPROM_ADDR` | NL: SCL/SDA to EEPROM pins 6/5, pins 1-4 and 7 on GND [V]; 0x50 from the 24C32 family address [I] |
| TPC51701 CFG 0x3C58: CFG=1, INCC 111 unipolar to GND, INx, BW 1, REF 011 external + buffer, SEQ 00, RB 0 | `CFG_ADC_CFG_BASE` | ds Table 2 [V]; NL: REFIN (pin 3) = `+2.5_VREF`, REF (pin 2) = `ADC_REF` caps only [V] |
| LSB 2.5 V / 65536 = 38.147 uV | `uvOf()` | ds transfer function [V] with REFIN 2.5 V [V NL] |
| tCONV 668 ns max, tCYC 1 us | `CFG_ADC_TCYC_US` 2 (1 us micros() resolution) | ds p9 [V] |
| CFG applies two frames later; 2 dummy conversions at power-up | read loop until the read-back names the channel, max 4 frames | ds p13 [V] |
| Channels: IN0 `INA_IN_HIGH`, IN1 `INA_IN_MID`, IN2 `INA_IN_LOW`, IN3 `LDO_VOLT`, IN4 `PSU_VMON`, IN5-7 and COM on GND; VDD +5V, VIO +3.3V | `kNet` | NL [V] |
| `LDO_VOLT` = OUT+_BUF x 182 k / (1 M + 182 k) = 0.153976, buffer, 22 R | `CFG_DIV_LDO_VOLT_PPM` | NL [V] |
| `PSU_VMON` = 24 V x 9.09 k / (100 k + 9.09 k) = 0.083326, buffer, 22 R | `CFG_DIV_PSU_PPM` | NL [V] |
| GAQY221S LED: 300 R from 3.3 V, IF recommended 5 to 30 mA | none (level only) | ds recommended conditions [V]; IF = (3.3 - 1.2) / 300 = 7 mA [I] |
| `RELAY_CTRL` drives the K1 coil FET gate, 10 k pull-down | `Ovp::openK1()` | NL [V] |

## 7. Not verified, to check on the bench [HW]

1. `check` after the first flash: rungs `i2c4`, `ads1115`, `tpc51701`, `self-test`, `ovp` OK. `ads1115` detail shows `cfg 0x8583` after a power cycle.
2. `i2c`: ACK from 0x48 and 0x50 (S13.1). Scope SCL: about 397 kHz, rise time with 2.2 k.
3. `ads` at `vout 0`, LDO off: AIN3 about 2.500 V; AIN0/AIN1 near 0. RDY misses stay 0 (else RDY_AD EXTI is not firing).
4. `adc 4`: 24 V in within 1 %. `adc 5`: code near 0 (IN5 on GND). `adc 3` at `vout 5`: OUT+ about 5 V (5.3).
5. CFG read-back: the rung needs bits 12:1 to match. If it fails with a constant value, the read-back bit order or the CFG bit 13 echo differs from the datasheet: report the printed value.
6. `selftest` at `vout 5`, `cal 1` (5.1 to 5.4). Diff under 0.5 %. **Risk:** the 47 k chain tolerance is not in the netlist; with 1 % parts the two chains can differ by up to about 1.75 % [I]. If a healthy board fails, the limit needs the owner's decision (wider limit or a stored ratio from S14), not a quiet change.
7. ADS1115 input impedance about 6 MOhm against the 41 k tap source: both taps read about 0.7 % low [I]. Same on both, cancels in the self-test; calibrate in S14.
8. `en cos 1`: three messages, EN_COS high about 100 ms after the command. With the OUT+ buffer pulled out of circuit (or its output held), phase B must FAIL and drop EN_COS. Do only with K1 open and the supply limit at 0.5 A.
9. 5.6: `ovp 6`, `vout 7`: trip message, EN_COS low, `faults` shows `ovp_trip`. Then `ovp 16`, `en cos 1` again.
10. OVP window with a ramp down (`vout 15` then `vout 0`, no load): no trip. If it trips, the 50 mV/ms envelope decay is too fast for this board.
11. I2C: repeated-start read and DMA with LAST on 2 bytes, and BTF clearing on START/STOP: RM wording is short; first `ads` proves it.
12. Phase A runs with the OUT+ and SENSE+ buffers on `VIN_REG_F` (RC from VPRE): needs the buck on, which the old interlock already requires [I].

## 8. Conflicts found

| # | Topic | Side A | Side B | Used |
|---|---|---|---|---|
| K1 | `RDY_AD` (PA9) | brief: "PIN_ADC_CONVERSION PB12 and PIN_RDY_AD PA9 (TPC51701)" | NL: `RDY_AD` = ADS1115 ALERT/RDY (pin 2) with a 10 k pull-up; TPC51701 has no ready pin wired. TEST-PLAN F7 and S13 agree with NL | NL: RDY_AD is the ADS1115 conversion-ready interrupt |
| K2 | TPC51701 CFG word | TEST-PLAN F8 / S12.1: 0x3C59 (RB=1, no read-back) | firmware 0x3C58 (RB=0) | read-back on, so `verify()` reads the chip and every reading proves its channel. 32-bit frames |
| K3 | ADS1115 mode | TEST-PLAN S13 firmware: continuous mode with the RDY interrupt | S5 needs several channels | single-shot per channel with the RDY interrupt. Continuous mode on one channel is for the sense loop (F15) |
| K4 | I2C clock | RM 21.12.2: FREQ 4 to 60 MHz | V3F HB bus = 100 MHz (`CFG_V3F_HCLK_HZ`) | WCH SDK `I2C_Init()` behaviour: FREQ 60, CCR from 100 MHz. [HW] item 2 |
| K5 | Self-test tolerance | TEST-PLAN 5.2: 0.5 % | resistor tolerance of the two 47 k chains not given in NL | 0.5 % as planned, [HW] item 6 |
| K6 | GAQY221S datasheet (MD) | electrical table lost its row labels in conversion | turn-on time read as 0.15 typ / 0.5 max ms [I] | settle is 46 ms anyway; owner to confirm from the PDF if it matters |
| K7 | Designators | CS 3aa: `U32` cal switch, `U27` / `U28` buffers | NL 12-13: photo-MOS is the SOP-4 part on `CAL_VOLT_MOS`; designators renumbered | nets only, in code and here |
| K8 | TEST-PLAN section 2 | "Nothing below F4 exists yet" | `SourceEnable`, `vout`, `ChargePump` exist in the firmware | stale line in the plan |
| K9 | Periodic self-test vs remote sense | CS 3aa: run periodically; closing the photo-MOS defeats remote sense | remote sense (F15) not written | 10 s period now; F15 must hold its correction while the self-test runs and 46 ms after |
| K10 | 5.6 "refuses or trips" | `vout` must stay unchanged (brief) | | OVP trips on the setpoint, `vout` itself does not refuse |

STATUS: DONE
