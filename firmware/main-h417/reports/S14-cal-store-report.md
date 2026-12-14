# S14 / F16 / S19: EEPROM, calibration store, settings store, guided calibration

Marks: [V] verified (build, host test), [I] inferred, [HW] needs the bench. Built only, never flashed.
Base: 6c19183, branch `s14-work`. Both cores build, `fw_rules: clean`, `Memory: PASS, both cores`, no warnings, `cal_test` PASS.

## Added

| Where | What |
|---|---|
| `board/Eeprom.*` | BL24C32 at 0x50 on I2C4 (DMA through `I2c4`). `read`, `write` (split at 32 B pages), `probe`. After each page the task lets the write cycle run (5 ms), then polls the address for the ACK (25 ms limit). Never waits. |
| `board/Store.*` | One record kept twice: magic, version, length, sequence, CRC32, payload. `load` takes the valid copy with the higher sequence. `save` writes the copy that is not the newest, reads it back, checks CRC and payload. |
| `board/Cal.*`, `board/CalMath.h` | The F16 calibration record, the apply API, the guided steps. `CalMath.h` is the arithmetic only, tested on the PC (`test/cal_test.cpp`, in `host_tests.bat`). |
| `board/Settings.*` | Separate settings record, own CRC and sequence. |
| rung `cal` | Last on the ladder, Optional, requires `i2c4`. Loads cal then settings. Bad record: defaults, fault, unit works. |
| `include/pa_cold.h` | `PA_COLD` marks console, guided and boot-load code (see Memory). |

Constants are in the `S14` block at the end of `include/board_config.h`. `CFG_I2C_MAX_BYTES` went 4 to 34 (2 address bytes + a page).

## EEPROM map (4096 B)

| Address | Size | What |
|---|---|---|
| 0x100 / 0x500 | 628 B each | calibration copy 0 / 1 |
| 0x900 / 0x940 | 24 B each | settings copy 0 / 1 |
| 0xFD0-0xFFF | 48 B | `eeprom test` area, crosses the page edge at 0xFE0 |

## Record image (both records)

| Offset | Bytes | Field |
|---|---|---|
| 0 | 4 | magic: "CAL1" 0x43414C31, settings "SET1" 0x53455431 |
| 4 | 2 | version (1) |
| 6 | 2 | payload length |
| 8 | 4 | sequence, 1 on the first save, +1 each save |
| 12 | 4 | CRC32 (IEEE, reflected) over bytes 0-11 and the payload |
| 16 | n | payload |

A wrong magic, version or length counts as bad. An erased copy (all 0xFF) is blank.

## Calibration payload (612 B, little endian)

Every map is `y = x + x*dg/2^24 + o`. `dg` is the gain minus 1.0 in Q24, so an all-zero record is the identity: defaults equal today's constants exactly [V host test: identity over -3 V..70 M units].

| Field | Type | Meaning |
|---|---|---|
| `date` | u32 | yyyymmdd, set with `cal set date` |
| `vset` | dg, o | OUT+ wanted (uV) to OUT+ to ask the VSET law for (uV). Used by `Setpoints::codeForMv` (so `vout`, RangeCmp sweeps). Its inverse (derived) is used by `Ovp` to turn a VSET code back to OUT+ |
| `ldo` | dg, o | LDO_VOLT pin uV to true pin uV. Used by `Ovp` and the `adc` print |
| `ads[4]` | dg, o | ADS1115 AIN0-AIN3 pin uV to true pin uV, inside `Ads1115::uv()` (so SENSE+, OUT_DIV, self-test, discharge all follow). `rawUv()` is the uncalibrated value |
| `cur[3]` | dg, o | current of range low, mid, high. Units: nA for low and mid, uA for high |
| `iset[5]` | i32 | measured uA minus nominal, at asked 1 mA, 10 mA, 100 mA, 1 A, 3 A. Piecewise line, extrapolated along the end segments, never below 0. Used by `Setpoints::isetSetUa` (`iset ma`) |
| `zlN` | u16 | zero-load points in use (44 by default, max 64) |
| `zlV[64]` | u16 | OUT+ of each point, 10 mV units |
| `zl[3][64]` | i16 | zero-load current per range (low, mid, high), 16 nA units |

Default zero-load axis (44 points): 0-3 V in 0.5 V steps, 3.1-4.5 V in 0.1 V steps (the INA240 bias step), 5-15 V in 0.5 V steps, 15.4 V.
Corrected current = line(raw) minus the zero-load value interpolated at OUT+ (`Cal::current`). Applied in `OutCurrent` (both the stream path, with the range the stream follows, and the single-read path, High line) [V build]. The acquisition stream values (`acq`, `log`) are not corrected yet: Acq is off limits for this task. The API is `Cal::current(range, raw, outMv)`.

## Settings payload (8 B)

`autoDischarge`, `outAtPowerUp`, `senseOn`, `rangeMode`, `display`, `logging`, 2 reserved. Only `autoDischarge` acts: `Relay::setAutoDischarge` is called after the load at boot and on every `set autodis`. `outAtPowerUp` is stored and never acted on (the unit boots with the output off, on purpose). The rest is stored for the panel and PC app.

## Console

| Command | Does |
|---|---|
| `eeprom` | ACK probe of 0x50 |
| `eeprom test` | S19: writes 48 B pattern A at 0xFD0, reads back, compares, then pattern B. Prints PASS/FAIL and ms |
| `cal` or `cal show [zl]` | state, sequence, each map as ppm and offset, ISET points; `zl` lists the zero-load table |
| `cal save`, `cal load`, `cal default` | save writes the older copy and verifies it; load re-reads; default clears RAM only |
| `cal set <field> <value>` | fields `vg vo lg lo a0g a0o ... a3g a3o log loo mig mio hig hio i1..i5 date`. `g` fields in ppm (+-500000), `o` fields in the map's unit, `i1..i5` measured uA |
| `cal step <what> <1\|2>`, `cal dmm <value>` | guided points, below |
| `cal 0\|1` | the old photo-MOS command, forwarded. It is now also `calsw` |
| `set`, `set save\|load\|default`, `set <autodis\|outon\|sense\|range\|disp\|log> <n>` | settings |

The old SelfTest command `cal [0|1]` was renamed `calsw` (a second `cal` could not be registered); `cal 0` and `cal 1` still reach it.

## Guided steps (S14)

The firmware never turns the output on, never closes K1 and never changes a range. The operator does that. `cal dmm` takes the DMM reading in V (or mA for currents), up to 6 decimals. Two points per line, any order; after the second point the fit is stored in RAM and printed. `cal save` keeps it.

| Step | Operator, then firmware |
|---|---|
| `cal step vset 1`, `cal dmm <V>`, `cal step vset 2`, `cal dmm <V>` | S14.1. Asks 1.000 V and 14.000 V through the plain law (cal bypassed). Operator reads OUT+ on the DMM, K1 open. Fit: measured to asked |
| `cal step ldo 1\|2`, `cal dmm <V>` | S14.2. Averages 16 reads of IN3, prints the raw pin uV. DMM on OUT+ at two voltages (any `vout`; the fit uses the raw pin value) |
| `cal step ads0 1\|2`, `cal step ads1 1\|2`, `cal dmm <V>` | S14.2. One ADS1115 scan of AIN0 or AIN1 (wait 50 ms after a voltage change). DMM on OUT+ (AIN1) or SENSE+ (AIN0) |
| `cal step low\|mid\|high 1\|2`, `cal dmm <mA>` | S14.3. Averages 16 reads of the range channel (IN0, IN1, IN2), prints the raw current. Point 1 zero load (type 0), point 2 about 90 % of full scale on a reference resistor, DMM current in series. The range must be forced to match (`range ...`) |
| `cal step iset 1..5`, `cal dmm <mA>` | S14.5. Asks 1 mA, 10 mA, 100 mA, 1 A, 3 A through the plain law (cal bypassed) and arms ISET. DMM current in a load resistor in CV mode |
| `cal step zl <low\|mid\|high> <k>` | S14.4 and 14.7. Set `vout` to point k (see `cal show zl`), range forced, K1 open. Takes 16 reads, applies the line, stores the value. Refuses if OUT+ is more than 150 mV from the point |

Checks in `cal dmm`: points too close, crossing, or a gain outside 0.25..4 are refused and the pair is dropped.

## Faults 44 and 45

| Code | Name | Severity | arg |
|---|---|---|---|
| 44 | `cal` | Warn | 1 bad CRC / version, 2 EEPROM I/O, 4 save failed |
| 45 | `settings` | Warn | 1 bad record, 2 EEPROM I/O |

A blank EEPROM (first boot) is not a fault: defaults, boot line says `cal blank #0`. `board_faults.cpp` got placeholders for 42 and 43 so the table index stays code - 32; the merge must put the other agent's entries there.

## Math [V host test, include `cal_test`]

- No 64-bit division: products are 64-bit and shifted, the gain quotient is `divQ24` (24 shift-subtract steps, checked against the 64-bit expression).
- Fit through 4 sample cases hits both end points within 1 unit and the middle within 1 unit; the VSET inverse round-trips within 1 unit.
- ISET with +2.3 mA offset and 0.4 % gain: asking `isetReq(want)` gives want within 3 uA + 10 ppm over 3.5 mA to 3 A; with no deviation it is exactly the identity.
- Zero-load interpolation checked at the points, between, below and past the table.
- With nothing saved: `vout`, `iset ma`, the OVP window, ADS and LDO readings and the guard current are bit for bit what they were (the identity paths reduce to the same integers; `codeForMv` checked by the compile-time `Fix::mulDiv` bounds).

## Memory (V5F, build against the same base)

| | Base 6c19183 | Now | Added |
|---|---|---|---|
| ITCM | 67664 B (51.6 %) | 77408 B (59.1 %) | +9744 B |
| DTCM | 107348 B | 108956 B | +1608 B |
| V5F flash | 68344 B | 78136 B | +9792 B |

ITCM split from the object files: hot about 2.0 KB (Eeprom step, `lin`, `isetReqUa`, `current`, OutCurrent change) and cold about 7.5 KB (marked `PA_COLD`: console, guided steps, reports, store, boot load) plus about 2 KB of strings. The linker script has no flash section for cold code (MEMORY_MAP rule 2: needs the I-cache), so all of it is in ITCM today. One rule `*(.text.unlikely .text.unlikely.*)` into flash would free about 9 KB. DTCM: `s_buf` 640 B (one record image), `s_d` 612 B, rest small. `MEMORY_MAP.md` updated (EEPROM map and sizes).

## Bench procedure (owner present; every test ends `vout 0` and `k1 0`)

Preflight: flash only the current build (`bash tools/flash_run.sh build`), read the first serial lines within 15 s. Expect a `cal` rung row: `cal blank #0, settings blank #0` (OK) on a fresh EEPROM.

S19 EEPROM (no analog, 24 V not needed beyond boot):
1. `i2c` shows 0x50 ACK. `eeprom` prints `0x50 ACK`.
2. `eeprom test` prints `test PASS` and a time near 20 ms (3 page writes x 5 ms, twice).
3. Optional: with SDA held low, `eeprom` prints `no ACK` (see step 8).

F16 round trip (S14.6):
4. `cal show`: all maps `+0 ppm +0`, ISET 1000 10000 100000 1000000 3000000.
5. `cal set vg 1000`, `cal set vo -500`, `cal set i1 3300`. `cal show` repeats them. `cal save` prints `saved #1`.
6. `cal save` again: `saved #2` (other copy). `cal load` prints `cal loaded #2`.
7. Power cycle. Boot row says `cal one copy #2` (or `ok`), `cal show` has the same values.
8. Fault path: with SDA held low (or the EEPROM unpowered) at boot, the row reads `cal I/O FAIL`, fault 44 arg 2, settings fault 45, defaults, the unit works. There is no command to corrupt a copy; the CRC choice is covered by reading the code only [I].
9. `cal default` then `cal show` all zero (RAM only); power cycle brings the saved values back.
10. `set autodis 1`, `set save`, power cycle, `dis` shows `auto` on without `dis auto 1`. `set autodis 0`, `set save`.
11. Output off: `vout 0`, `k1 0`.

S14 calibration (after the rework; K1 open until stated; 6.5-digit DMM on OUT+, output on as in S3):
12. 14.1: `vout`-free path: `cal step vset 1`, read DMM, `cal dmm <V>`, `cal step vset 2`, `cal dmm <V>`. Then `vout 1`, `vout 5`, `vout 10`, `vout 14`: DMM within 1 mV [I]. `cal save`.
13. 14.2: `cal step ldo 1`, `cal dmm`, `cal step ldo 2`, `cal dmm` at two OUT+ values; `cal step ads0` and `ads1` likewise, `cal save`. Compare `ads` and `adc 3` against the DMM.
14. 14.3: per range: force the range, zero load `cal step <r> 1`, `cal dmm 0`, then reference resistor and DMM current `cal step <r> 2`, `cal dmm <mA>`. Check 50 % and 90 % FS.
15. 14.5: `cal step iset 1..5`, `cal dmm <mA>` each. Then `iset ma 20` and the KP/Keithley current: within 0.1 mA [I] (the S9 offset of 2.3 mA is the point at 1 mA).
16. 14.4 and 14.7: K1 open, no load, force a range, for each of the 44 points `vout <V>`, `cal step zl <r> <k>`. Run twice; the difference between the runs is the residual (S14.7 expects under 100 nA in the low range). `cal save`. A script drives this: `cal show zl` lists the points.
17. 14.6: power cycle, `cal show`, spot-check `vout 5` on the DMM.
18. `vout 0`, `k1 0`.

## Not verified [HW]

- Whole EEPROM path on the board: I2C 34-byte writes, the write cycle, ACK polling timing. I2c4 timeout is 5 ms; a 34-byte transfer needs about 0.9 ms [I].
- The 5 ms write cycle: BL24C32 datasheet max is from memory [I]; the poll limit is 25 ms.
- Boot time added: two reads of each record, about 45 ms [I]; the rung budget is 150 ms.
- Corrupted-copy recovery (CRC, version) is by reading the code and the host test of the arithmetic only. Store.cpp itself has no host test.
- Guided steps: the capture and fit were not run on hardware. `cal step zl` needs `Ovp::outMv` fresh (the OVP sampler runs while the buck is on).
- `outAtPowerUp`, `senseOn`, `rangeMode`, `display`, `logging` are stored only.
- Acq stream values are not corrected (Acq not touched).

## Open risks

- Console tables: `CFG_CONSOLE_TABLES_MAX` is 20. S14 adds one table (`Cal::cmds` holds `cal`, `set`, `eeprom`). With five agents merging, count the `Console::add` calls.
- Merge points: `Ladder.cpp` rung enum and step table, `App.cpp` (one `add`, one `Cal::task()`), `board_faults.h/.cpp` (44, 45, placeholders 42 and 43), `board_config.h` (end block, and `CFG_I2C_MAX_BYTES`).
- `cal` command name: SelfTest's `cal` is now `calsw`. Any note or script that sends `cal 1` still works through the forward.
- Zero-load table subtracts from every corrected current; if the table is wrong at some OUT+ the guard current in `OutCurrent` is lower than raw by that value (at most 0.5 mA in the table's range). Defaults are zero.
- Gain map direction for VSET is measured to asked; `cal set vg` in ppm is that same direction (positive = ask more).

STATUS: DONE
