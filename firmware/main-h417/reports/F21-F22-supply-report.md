# F21 short guard and supply-drop fault

F22 (LDO power limit, 5 W) was dropped 12-14 and approved by the owner 12-17. Written: `ProtectLogic::PowerLimit`, `Setpoints::isetCap`, console `power`, screen mode CP, SCPI questionable bit 3. Bench: PASS, HW26 26.104. The rest of this report is about F21.

## What was built
- **Changed 12-17 (owner, HW26 26.99)**: 5 ms over the limit + 15 mA (`CFG_ILIM_TRIP_SLOW_US`), 1 ms over the limit + 0.5 A (`CFG_ILIM_FAST_MA`). The limit is the calibrated one. The 1 ms figures below are the first version.
- `include/board_config.h`: `CFG_ILIM_TRIP_MARGIN_MA` 15, `CFG_ILIM_TRIP_MS` 1, `CFG_ILIM_SAMPLE_US` 250, `CFG_ILIM_MAX_GAP_US`, `CFG_ILIM_HOLDOFF_US/_STEP_MA`, `CFG_SUPPLY_*` (LOW 17000 mV, HYST 500, PERIOD 10 ms, OK 5 ms, PG 30 ms). `CFG_CONSOLE_TABLES_MAX` 16 to 20 (the table was full).
- `include/board_faults.h`, `src/v3f/board_faults.cpp`: `FAULT_ILIM_TRIP` 35 (arg mA), `FAULT_SUPPLY_DROP` 36 (arg 24 V input mV). Retained like the OVP trip: `Fault::raise` writes the retained store; `faults` shows both.
- `src/board/ProtectLogic.h`: pure logic (host-testable). `src/board/Protect.h/.cpp`: console `fold [0|1]` (default on), `supply`.
- `src/board/OutCurrent.cpp`: every IN2 reading is passed to the guard (no new polling loop). While armed (fold on, LDO on, K1 closed) the read period is 250 us, otherwise 2 ms as before. `fold` prints reads and the largest gap, so the rate is checked on the bench.
- `src/v3f/App.cpp`: three small insertions (include, `Console::add`, `Protect::task()`).

## Behaviour
- F21: current over the applied ISET limit (code to mA by the CC law, so it follows the console limit) by 15 mA for 1 ms in a row. A gap over 600 us restarts the count. A limit drop over 20 mA gives a 5 ms hold-off. Trip order: K1 open, EN_COS low, VSET 0, fault. Only the foldback case (limit under ~50 mA) can trip: a short at a higher limit folds below it.
- Supply drop, only with the buck on: 24 V input (PSU_VMON, TPC51701 IN4) under 17.0 V (re-arm at 17.5 V), PSU_OK low 5 ms, or PG_LMR low 30 ms after it was high (the 9 ms tracking dip does not count). Hardware has already dropped buck, LDO and pump. Firmware order: K1 open, EN_COS low, VSET 0, EN_LMR low, then the fault with the input mV and uptime. The pump is left to the hardware (`pump 0` under load is the S7.10 hazard). Output stays off until `en lmr 1`.
- No `status` command exists in the firmware; none added.
- [I] 17 V threshold and 15 mA margin are inferred; tune on the bench.

## Check
- Host test `test/protect_test.cpp` (MSVC, `D:/BetterSPICE-temp/agents/fw-f21f22/b.bat`): ALL PASS. Trip at 1000 us over at 100 us and 250 us sampling; no trip on a 0.5 ms spike, twice in a row; no trip at or under the margin; gap restart; hold-off after a limit drop; counter wrap; supply hysteresis (trip under 17000, clear at 17500); 30 ms debounce.
- `pio run -e main_v3f`: SUCCESS, `fw_rules: clean` (both cores), no warnings. V3F: RAM 442332 of 524032 B (84.4 %), flash 117136 of 131072 B (89.4 %). V5F: RAM 3436 of 392704 B, flash 1468 of 262144 B.

## ACCEPTANCE
| # | Item | Result |
|---|---|---|
| 1 | F21 code, constants, console `fold`, fault log, trip unit test | PASS: `Protect.cpp`, `ProtectLogic.h`, `board_config.h`, fault 35; host test ALL PASS |
| 2 | Supply-drop fault code, retained, threshold/hysteresis unit test | PASS: fault 36 through `Fault::raise` (retained store); host test ALL PASS |
| 3 | `pio run -e main_v3f` passes, fw_rules clean, no new warnings, map sizes both cores | PASS: sizes above |
| 4 | Bench checks for the owner listed | PASS: next section |

## BENCH CHECKS FOR THE OWNER
Not flashed. Output off after every test (`vout 0`, `k1 0`).
1. Read rate: `en lmr 1`, `iset ma 100`, `vout 5`, `en cos 1`, `k1 1`, then `fold`. Expect `armed`, reads rising fast and max gap under ~600 us. If the gap is larger, the 1 ms guard is not met: report it.
2. F21 short: 24 V in, `iset ma 1`, short the posts, `k1 1` into a 5 V setpoint (or short with K1 closed). Expect `FOLD TRIP` within ~1.3 ms, K1 open, EN_COS low, no current after it, `faults` lists `ilim_trip` with arg about 67. Repeat with `fold 0`: no trip, ~67 mA flows.
3. F21 no false trip: 10 V, 100 mA limit, resistor load (CC and CV), `fold` trips stay 0. Lower the limit by console with load running: no trip.
4. Retained: `reboot`, `faults` still shows `ilim_trip` (counts and log).
5. Supply drop: output on at 5 V, K1 closed, lower the KORAD 24 V limit or voltage until it drops under 17 V. Expect `SUPPLY DROP`, K1 open, EN_COS low, EN_LMR low, `faults` shows `supply_drop` with the input mV and time. `supply` shows the input voltage. Then `reboot`: fault still logged.
6. 9 ms PG_LMR tracking dip (vout 1 to 5 step) must not raise `supply_drop`.

STATUS: SOLVED
