# S12 continuous TPC51701 acquisition (F14)

Code only. Not flashed. Branch `s12-work`. Tags: [V] verified in a document or the build, [I] inferred, [HW] needs the bench.

## What was built
- `src/board/Acq.h/.cpp` (new): the acquisition. Console `acq start|stop|status|stats`, `log <n>`. Ladder rung `acq` (Degraded, after `adc`), idle until `acq start`.
- `include/board_config.h`: one S12 block, every constant (rate, CNV width, SCK limit, rings, lag probe, settle, timeouts, DMA channels, DMAMUX requests, shunt gains).
- `include/board_faults.h`, `src/v5f/board_faults.cpp`: `FAULT_ACQ` 40, warn. Arg: 1 slip, 2 SPI2 overrun, 3 DMA error, 4 reader overrun, 5 pause too long, 6 lag probe, 7 gap. If S11 also took 40, renumber one at the merge.
- `src/board/Spi2.*`: bus lending (`lend`, `unlend`, `runParked`, `lent`, `parked`). `spi` shows "lent to acq".
- `src/board/Adc51701.*`: while Acq owns the converter, `read()` and `busy()` go to Acq; `idle()`, `rearm()` added.
- `src/board/OutCurrent.*`: while Acq runs, the current is the mean of the stream's valid current samples since the last pass, at the same period (250 us armed, 2 ms otherwise), and it feeds the F21 fold guard in every range.
- `src/board/ChargePump.*`, `src/board/RangeCmp.cpp`: `Acq::rangeChanged()` on every range pin change and comparator edge; `ChargePump::holdNow()`.
- `src/system/DbgUart_h417.*`: `room()`, so `log` prints only what the TX ring holds.
- `src/v5f/App.cpp`, `src/v5f/Ladder.cpp`: console table, `Acq::task()` before `Adc51701::task()`, the rung.
- `tools/size_budget.py`: ALLOW_RAM for the two 32 KB rings. `DATA/MEMORY_MAP.md`: DTCM row and the buffer table.

## Design
**Timing.** TIM9 (HB2, 100 MHz) period 125 counts = 1.25 us = 800 kSPS aggregate [V build: `acq stats` prints the set rate from PSC/ATRLR]. CH3 PWM1 on PB12 AF8 drives `ADC_CONVERSION` high for counts 0-2 (30 ns): the rise starts conversion N. The CH3 compare (CNV fall) is a DMA request: DMA1 ch7 writes the next 16-bit CFG word to SPI2 DATAR, SPI2 clocks one 16-bit mode-0 frame at 25 MHz (HCLK/4, 640 ns). DMA1 ch8 stores each received word in the RX ring. No CPU per sample. TIM10 counts TIM9 updates (ITR3, external clock 1) for the rate and gap check.

**Rings.** RX and TX rings, 16384 frames each, circular, in DTCM; the frame number is the index. The TX ring is the plan: odd frames IN3 (`LDO_VOLT`, OUT+), even frames the current channel of the range in force: low IN0 (`INA_IN_HIGH`, 200 R), mid IN1 (`INA_IN_MID`, 2 R), high IN2 (`INA_IN_LOW`, 20 mR). `task()` writes the plan 8 to 512 frames ahead of the DMA with interrupts off. CFG word = `(0x3C58 | RB=1 | ch << 7) << 2`, 14 bits MSB first.

**Timing as built (F28, 12-15, supersedes the timing paragraph and risk 1).** Read after conversion: CNV high 680 ns (tCONV 668 ns max), its fall starts the DMA frame, MSB on SDO at CNV fall (ds Fig 7, no busy indicator). SCK 50 MHz (HCLK 200 MHz / (BR + 2)) with SPI2 HSRXEN late sampling (RM 23.4.10); quiet 40 ns (tQUIET). Reading during conversion gave ~0 on every code: the frame overran tDATA 263 ns. Frame i reads the conversion of its own period; lag 2 measured. On a DAC write the frame in flight finishes before CNV is held high (CNV high puts SDO in high impedance). Bench: F28 28.10-28.13.

**Lag.** The data in frame i comes from the CFG word sent at frame i - lag. Datasheet reading: lag 2 (a CFG written during conversion N applies to N+1, read during N+2) [I]. Measured at every start: the TX ring is all IN5 (GND) except one IN4 (`PSU_VMON`, about 52 000 codes) at frame 16; the RX frame that shows a code over 16384 gives the lag (1..4). None: default 2 and the start line says "default". More than one: FAULT_ACQ 6, stop. Each sample is tagged with the channel read back from the TX ring at i - lag, so a channel change never shifts the data.

**Range following.** The physical range: pump off = low; forced range; hold mid/step = mid; hold high = high; else the comparators. `rangeChanged()` (ChargePump, comparator ISR, and a poll every pass) rewrites the unsent even frames and queues the frame it took effect at. A current sample is valid when its channel can read that range (IN0 only in low, IN1 in low and mid, IN2 always), it was converted at least 8 frames (10 us) after the change, and it is under 65000 codes. Others are "blank": kept for `log`, left out of stats and the fold guard.

**Single reads while running.** `adc 3` and the active current channel: the next sample converted after the request. Any other channel (`adc 4`, the supply watch every 10 ms, the range holds' IN1/IN2): one CFG word put into an odd (IN3) frame ahead, so IN3 loses one sample per request. Timeout 2 ms gives the usual failed read. OVP keeps its 100 us IN3 read, served from the stream.

**Checks.**
| Check | How | On trip |
|---|---|---|
| Slip | TX and RX DMA positions differ by more than one frame | FAULT_ACQ 1, stop |
| SPI2 overrun | STATR.OVR while running | FAULT_ACQ 2, stop |
| DMA error | TE on ch7 or ch8 | FAULT_ACQ 3, stop |
| Reader overrun | the reader more than about 13 800 frames behind | FAULT_ACQ 4, skip to a quarter ring back, count drops |
| Pause too long | a DAC pause over 200 us | FAULT_ACQ 5, stop, bus handed back |
| Gap | every 100 ms: TIM10 periods - frames - paused periods > pauses + 2 | FAULT_ACQ 7, counted in `gaps` |

A stop by fault prints `ACQ STOP: <why>` and every user falls back to single reads. The fault is raised once per start.

## SPI2 arbitration with the VSET DAC8551
- `acq start` waits (state "starting", up to 20 ms) until no single read is in flight and Spi2 is idle, then `Spi2::lend()`. While lent, Spi2 refuses any transfer to the TPC51701 chip select.
- A VSET write (`Setpoints`, mode 1, 20 MHz) is accepted and parked; Spi2 calls Acq's `onPark()`: CC3 DMA request off, CNV forced high (TPC51701 deselected, its SDO off), TIM9 update interrupt on.
- The next update interrupt (the last frame is done) parks DMA1 ch8's request (DMAMUX 0x7F) and calls `Spi2::runParked()`: Spi2 sets mode 1 and sends the DAC frame on its own DMA1 ch3/ch4. Its completion interrupt calls Acq back: 16-bit mode 0 restored, DATAR/OVR cleared, ch8 request back, CNV back to PWM, CC3 request on.
- About 4 us per DAC write: 2-3 samples per channel. The first 3 frames after a pause are dropped (stale conversion). Counted in `acq status` (pauses, periods).
- `Setpoints` ramp steps every 100 us still see `Spi2::busy()` as before, so the ramp and the fold guard are unchanged.

## DMA, timers, pins
| Resource | Use | Note |
|---|---|---|
| TIM9 CH3, PB12 AF8 | CNV (`ADC_CONVERSION`) | [V DS AF table]; back to GPIO output high after stop |
| TIM10 | counts TIM9 periods | ITR3 = TIM9 TRGO [I RM table] |
| DMA1 ch7 | TX ring to SPI2 DATAR, request TIM9_CH3 (41) | High priority, HT/TC interrupts count half rings |
| DMA1 ch8 | SPI2 DATAR to RX ring, request SPI2_RX (66) | Very high priority |
| DMA1 ch1/2, 3/4, 5/6, DMA2 ch1 | untouched | USART7, SPI2 single transfers, I2C4, LCD |

DMAMUX: the SDK writes request - 1, so field 0 is TIM1_CH1, not "none". Idle channels are parked at 0x7F [I]; `verify` checks it.

## Memory
| Build | Code RAM | Data RAM | Image |
|---|---|---|---|
| V5F | 65 420 B of 128 KB (49.9 %) | 107 308 B of 255 KB (41.1 %) | 66 100 B of 256 KB (25.2 %) |
| V3F (unchanged) | 16 492 B of 64 KB (25.2 %) | 380 076 B of 447 KB (83.0 %) | 17 376 B of 128 KB (13.3 %) |

Acq in DTCM: RX ring 32 KB, TX ring 32 KB, flags 16 KB, log snapshot 8 KB = 88 KB. Halving both rings saves 32 KB if needed.

## Check
- `pio run -e main_v3f` (builds V5F too) and `pio run -e main_v3f_debug`, `PLATFORMIO_BUILD_DIR=D:/pio-build/agent-s12`: SUCCESS, elf files under `D:/pio-build/agent-s12/` (the env var overrides the ini's `build_dir`), `fw_rules: clean` both cores, `Memory: PASS, both cores`, no compiler warnings.
- ISR names bound in the vector table (`nm`: `TIM9_IRQHandler`, `DMA1_Channel7_IRQHandler`, `DMA1_Channel8_IRQHandler` strong).
- Host tests not run: fixmath.h, Fmt, Fat32, FontPack and ProtectLogic were not touched.

## Risks for the bench [HW]
1. **Read during conversion.** The frame starts about 230 ns after the CNV rise (30 ns pulse, about 200 ns DMA and SPI start [I]) and ends about 870 ns after it; tCONV is 668 ns max. If the TPC51701 needs the read done before the end of conversion, or changes SDO at the end of conversion with CNV low, the codes come out garbled or shifted by a bit. Symptom: 12.1 codes far from 1313 or noisy in the high bits; the lag probe fails (FAULT_ACQ 6). Knobs in `board_config.h`: `CFG_ACQ_SCK_MAX_HZ` 50000000 (320 ns frame, mode 0 may be too fast for SDO), or a lower `CFG_ACQ_SPS` to separate rate from timing.
2. **DMA start latency** `CFG_ACQ_DMA_LAT_CNT` 20 counts is an estimate. A static_assert checks the frame fits the period with it.
3. **TIM10 slave count** (ITR3 = TIM9) is from the RM table [I]. If wrong, `acq stats` shows "counted 0 /s" and gaps never trip; samples still flow.
4. **OVP during start and stop.** For the few microseconds of "starting" and "stopping", OVP gets no IN3 reading (reads refused, not failed, so no false trip).

## BENCH PROCEDURE (TEST-PLAN 12.1-12.7)
Setup (TEST-PLAN S12): 24 V in, 0.5 A limit on the supply; DMM; scope with the long ground clip at one fixed ground point, clipped with the output off; 1 kOhm and 10 kOhm resistors. Output off after every test and before any rewiring: `vout 0`, `k1 0`.

| Step | Commands | Expect |
|---|---|---|
| 0 | boot, `check` | rung `acq` OK: "idle, 800000 SPS on TIM9, DMA1 ch7/ch8" |
| 12.1 | output off. `adc 0`, `adc 1`, `adc 2` (single reads). Then `acq start`, wait 1 s, `acq stats` | single reads: code about 1313 (50.08 mV). Start line: "acq running: 800000 SPS, IN3 + IN0 (low), lag 2 measured" (lag may differ: it must say measured). Stats: IN0 mean about 0.0501 V, I about 0 uA; IN3 about 0 V |
| 12.2 | `acq stop`. `en lmr 1`, `vout 15`, `en cos 1`, no load. `adc 3`. `acq start`, `acq stats`, `adc 3` | `adc 3`: 2.3096 V (15 x 0.153976), same while running; stats IN3 OUT+ mean 15.00 V (DMM on OUT+ within a few mV) |
| 12.3 | running: `adc 4` | 2.000 V (24 V x 0.0833); `acq status` aux count +1 |
| 12.4 | running: scope on `ADC_CONVERSION` | 800 kHz, 1.25 us period, 30 ns high, jitter under 10 ns (timer-driven) |
| 12.5 | running, 10 s: `acq stats`, `acq status` | TIM9 set 800000 Hz, counted about 800000 /s, frames about 800000 /s; IN3 about 400000 /s, the current channel about 400000 /s; gaps 0, slips 0, overruns 0 |
| 12.5b ranges | 10 kOhm on the posts, `vout 1`, `k1 1` (0.1 mA): `acq stats`. Output off, 1 kOhm, `vout 5`, `k1 1` (5 mA): `acq stats`. `range high`, `acq stats`, `range auto` | 10 kOhm at 1 V: IN0 (low), I mean about 101 uA (100 uA load + 0.8 uA OUT+ divider). 1 kOhm: IN1 (mid), about 5.0 mA. Forced high: IN2, about 5 mA (20 mR, coarse). Keithley or DMM in series agrees within the range's accuracy. Range follows within 10 us: blanks rise by a few per change |
| 12.5c DAC | running, output on: `vout 10`, `vout 5`, `vout 10` | ramps as before, no `ACQ STOP`, no OVP trip; `acq status` pauses rise (one per DAC write), drops about 3 per pause, slips 0. `fold` still armed with reads rising |
| 12.6 | output on 5 V, no load, `range low` then `acq stats` twice (1 s apart), the second line counts; repeat `range mid`, `range high` | rms noise at 400 kSPS per channel: low range IN0 about 0.111 uA rms (TEST-PLAN figure for 400 kSPS). 800 and 267 kSPS points need a rebuild with `CFG_ACQ_SPS` (scan halves it per channel), not in this build |
| 12.7 | output on 10 V, 1 kOhm: `log 400` | IN3 rows (every second line, 2.5 us apart): the 1.1 MHz `VPRE` ripple folds to 100 kHz at 400 kSPS per channel (a 4-sample pattern); at 800 kSPS one channel it would be 300 kHz. May be under the noise [I] |
| end | `acq stop`, `vout 0`, `k1 0` | "acq stopped"; `adc 3` single reads work again; `spi` no longer says lent |

**Pass:** 12.1-12.5. **Fail signs:** codes shifted by one channel (IN3 numbers in the current lines): lag; `ACQ STOP` with a reason: see Risks; `faults` lists `acq` with the arg kind.

## ACCEPTANCE
| # | Item | Result |
|---|---|---|
| 1 | Acq: timer CNV, DMA SPI frames, DTCM rings, sequencing with lag, range following, counters, overrun/gap faults | PASS (code), [HW] bench |
| 2 | `acq start/stop/status/stats`, `log <n>` streamed through the DMA console | PASS (code) |
| 3 | `adc <ch>` works stopped and running; fold guard from the stream | PASS (code) |
| 4 | SPI2 shared with the VSET DAC, design explained | PASS: section above |
| 5 | Both cores build, fw_rules clean, Memory PASS, no warnings, MEMORY_MAP updated | PASS |
| 6 | Bench procedure 12.1-12.7 | PASS: above |

STATUS: DONE
