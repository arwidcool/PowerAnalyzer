# S11 discharge path: firmware and bench procedure

Marks: [V] verified, [I] inferred, [HW] needs the bench. Code built only, never flashed.

## What was built

`dis [0|1]` in `src/board/Relay.cpp`. Path: `PWR_OUT` to RLY1 contact to 2 x 47 R to `RLY_FET` to GND (94 R) [V netlist].

| Item | Behaviour |
|---|---|
| `dis 1` | Refused (one line) while EN_COS is high or the self-test runs, VSET target is not 0, K1 is closed. Else `RELAY_CTRL_FET` (RLY1 coil) high. |
| Settle | `CFG_DISCHARGE_RLY1_MS` = 10 ms, non-blocking (one state in `Relay::task()`). Then `RLY_FET` high. |
| `dis 0` | `RLY_FET` low first, then after `CFG_DISCHARGE_FET_OFF_MS` = 1 ms `RELAY_CTRL_FET` low. |
| Guard time-out | `CFG_DISCHARGE_MAX_MS` = 10 s from `RLY_FET` on: both off (same order), fault `discharge_timeout` (code 40, arg = last SENSE+ mV). |
| Early stop | SENSE+ (ADS1115 AIN0, non-blocking `Ads1115::scan`) below `CFG_DISCHARGE_STOP_MV` = 500 mV: off, prints the time. |
| `dis` | Status: state, pin levels, SENSE+ while on, last result (reason, ms). |

Interlocks:
- `en cos 1` and the EN_COS apply after the self-test are refused while the path is on (`SourceEnable` gate).
- `k1 0|1` and `Relay::closeK1()` are refused while the path is on.
- `vout <V>` above 0 is refused while the path is on.
- Backstop in `Relay::task()`: EN_COS high or VSET target not 0 with the path on turns it off at once ("interlock").
- `Relay::verify()` checks the levels against the state; at boot (state off) both pins must be low and driven.
- `Relay::safe()` drives both low and clears the state.

Constants (all in `board_config.h`):
- 10 ms RLY1 settle: Omron G5NB-1A operate time, 7 ms max from memory plus margin [I]. The datasheet is not in the repo.
- 1 ms FET-off before the coil: lets the gate discharge so the contact opens with no current [I].
- 10 s guard and 0.5 V: owner 12-14 and TEST-PLAN S11 [V].

## Early stop: what it can and cannot see

- `LDO_VOLT` (TPC51701 / `Ovp::outMv`) is OUT+_BUF. K1 is open during discharge, so it does not see the posts. Not usable [V by schematic reading, I].
- SENSE+ (ADS1115 AIN0) sees the posts only if the sense lead is on the capacitor [HW]. It is non-blocking (conversion 860 SPS, RDY interrupt).
- The tap has 41 k x 100 nF = 4.1 ms lag [V NL]: the reading is high during a fast fall, so the stop is late by a few ms, never early [I].
- No sense lead: SENSE+ reads about 0 and the first reading stops the pulse at once. Safe, but the test shows "below 0.5 V" with no real fall. Step 11.0 below checks this.

## Rating and time-out (owner 12-14)

The two 47 R 2 W resistors (R73/R74) are kept. At 15 V each dissipates 1.2 W, at 15.6 V 1.3 W, continuous: within rating. So the path may run continuously and there is no 200 ms cut. The pulse ends below 0.5 V on SENSE+. A 10 s guard time-out (`CFG_DISCHARGE_MAX_MS`) forces both off and raises `discharge_timeout`; it catches a DUT that keeps driving the posts.

The SENSE+ lead must be on the cap. With a first SENSE+ reading below 0.5 V the pulse stops at once (no lead reads about 0). With no reading at all (ADS1115 down) the pulse runs to the 10 s guard.

1000 uF from 15 V: tau 94 ms, 0.5 V after 3.4 tau = about 320 ms, plus the tap lag [I].

## Bench procedure (TEST-PLAN 11.1 to 11.3)

Setup [HW]. Supply 24 V, limit 0.5 A. Scope on `PWR_OUT` (red post), long ground clip, trigger falling edge at 14 V, 50 ms/div. Second probe on `RLY_FET` drain optional. Cap 1000 uF, rated 25 V or more, observe polarity. SENSE+ lead on the cap, SENSE- on its minus. Tell the owner to connect, wait for go. Output off when idle (`vout 0`, `k1 0`).

| Step | Console / action | Expect |
|---|---|---|
| 11.0 | `dis` | `discharge off (RELAY_CTRL_FET low, RLY_FET low)` |
| 11.1 | `en lmr 1`, `iset ma 100` (or the usual ISET), `en cos 1`, `vout 15`, `k1 1`. Cap on the posts charges. Then `ads`: SENSE+ near 15 V. Then `vout 0`, `en cos 0`. | K1 opens with EN_COS. `PWR_OUT` holds near 15 V (scope, DMM). SENSE+ from `ads` agrees. If SENSE+ reads 0 the sense lead is not on the cap: fix before 11.2. |
| 11.1b | `dis 1` with EN_COS still high (do this before `en cos 0`) | `refused: LDO on: 'en cos 0' first`. Same for `k1 0`/`vout 5` after `dis 1` (refused: discharge on). |
| 11.2 | Arm the scope single, 100 ms/div. `dis 1` | Console: `discharge on: RLY1, FET in 10 ms, stop below 0.5 V or at 10 s`. Scope: click, 10 ms later `PWR_OUT` falls exponentially. Tau = 94 ms +-20 % (75 to 113 ms); 15 V to 5.5 V (1 tau) in 75 to 113 ms. |
| 11.3 | Early stop on the 1000 uF cap | Pulse ends by itself at about 320 ms (15 V to 0.5 V, 3.4 tau): console `discharge off: below 0.5 V, <n> ms`, n about 300 to 450 (tap lag adds a few ms). No fault. Both pins low (`dis`). `PWR_OUT` below 0.5 V after. |
| 11.4 | Guard time-out. Hold the posts with the KP184 in CV at 5 V (or a bench supply at 5 V), no cap. `dis 1` | SENSE+ stays at 5 V, no early stop. After 10 s: `discharge off: time-out, 10000 ms, SENSE+ 5.0 V`. `faults` shows `discharge_timeout`. Both pins low. The source sees about 53 mA for the 10 s. |
| 11.5 | `dis 1` then `dis 0` at once, and `dis 0` mid-fall on the 1000 uF cap | `discharge off: stopped, <n> ms`. Pins low in `dis`. Fall stops on the scope. | Also a small cap (100 uF): early stop at about 32 ms [I].
| 11.6 | `dis 1`, then `en cos 1` and `vout 5` while it runs | Both refused. (Backstop: only reachable by a path that skips the console.) |
| 11.7 | Reset the board mid-discharge is not needed. Power up: `dis`, `boot` | `relay` rung PASS, path off [V by code]. |

Pass: tau within +-20 % at 11.2, early stop below 0.5 V at about 320 ms with no fault (11.3), time-out fault at 10 s with the posts held (11.4), no fault on 11.5. Fail: no fall, check `RELAY_CTRL_FET` high on `dis`, RLY1 coil +12V, the click, then `RLY_FET`.

Watch on the scope:
- `PWR_OUT`: flat, click, exponential fall, flat at the end. A step at the click means RLY1 contact bounce [HW].
- The time from `dis 1` to the fall start (RLY1 operate plus 10 ms): measure it. If the contact is later than 10 ms the settle constant needs raising.
- Hold the posts with the cap only: nothing else may load them.

## Not done

- Not flashed, not run [HW].
- RLY1 operate time and contact bounce: from memory, measure at 11.2.
- TEST-PLAN.md S11 Safety, Firmware and the F11 row updated to the 10 s guard and continuous rating.
- Merge notes: shared files touched in their own blocks: `board_config.h` (after `CFG_RELAY_SAMPLE_MAX_MS`), `board_faults.h/.cpp` (code 40 appended), `SourceEnable.cpp` (one gate line), `Setpoints.cpp` (vout refusal). `App.cpp` unchanged: `Relay::cmds` and `Relay::task()` are already wired.

STATUS: DONE
