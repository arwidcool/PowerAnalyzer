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
| Stop | After `CFG_DISCHARGE_MIN_MS` = 1000 ms: SENSE+ (ADS1115 AIN0, non-blocking `Ads1115::scan`) below `CFG_DISCHARGE_STOP_MV` = 500 mV: off, prints the time. |
| `dis` | Status: state, pin levels, SENSE+ while on, last result (reason, ms). |

Auto discharge (owner 12-14: a user option from the PC app or the panel):
- `dis auto 1|0` sets it, `dis` shows it. API: `Relay::setAutoDischarge(bool)`, `Relay::autoDischarge()`. Default off.
- Not saved yet: RAM only, off at every boot. It goes into the settings store with S14/F16, and the USB protocol (S16) and the display call the API.
- The one hook is the falling edge of EN_COS, seen in `Relay::task()`. Every way EN_COS ends passes it: `en cos 0`, OVP, fold trip, supply drop, PG_LMR loss. The fault of a trip is raised before and is never hidden or cleared.
- On the edge it waits for the interlocks (K1 open, VSET 0, no self-test) up to `CFG_DISCHARGE_AUTO_WAIT_MS` = 2 s [I], then starts the same discharge: 1 s minimum, 10 s guard. If the interlocks never allow it: `auto discharge skipped: <why>`.
- EN_COS going high again cancels a pending start. `dis auto 0` cancels it too. Manual `dis 1|0` works as before.
- After a supply drop the +12V RLY1 coil may be dead; the path then does nothing [I].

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
- No sense lead: SENSE+ reads about 0, so the 0.5 V check proves nothing and the path runs the fixed 1 s minimum. Step 11.1 checks the lead with `ads`.

## Rating and time-out (owner 12-14)

The two 47 R 2 W resistors (R73/R74) are kept. At 15 V each dissipates 1.2 W, at 15.6 V 1.3 W, continuous: within rating. So the path may run continuously and there is no 200 ms cut. The pulse runs at least 1 s (`CFG_DISCHARGE_MIN_MS`, about 10 tau of 1000 uF on 94 R: 15 V falls below 1 mV), then ends below 0.5 V on SENSE+. A 10 s guard time-out (`CFG_DISCHARGE_MAX_MS`) forces both off and raises `discharge_timeout`; it catches a DUT that keeps driving the posts.

The 0.5 V check needs the SENSE+ lead on the cap. Without it SENSE+ reads about 0 (K1 is open) and the path runs the fixed 1 s. If SENSE+ is still 0.5 V or more after 1 s it keeps going until it drops or the 10 s guard fires. With no reading at all (ADS1115 down) it runs to the 10 s guard.

1000 uF from 15 V: tau 94 ms, 0.5 V after 3.4 tau = about 320 ms, but the pulse still runs to 1.0 s.

## Bench procedure (TEST-PLAN 11.1 to 11.3)

Setup [HW]. Supply 24 V, limit 0.5 A. Scope on `PWR_OUT` (red post), long ground clip, trigger falling edge at 14 V, 50 ms/div. Second probe on `RLY_FET` drain optional. Cap 1000 uF, rated 25 V or more, observe polarity. SENSE+ lead on the cap, SENSE- on its minus. Tell the owner to connect, wait for go. Output off when idle (`vout 0`, `k1 0`).

| Step | Console / action | Expect |
|---|---|---|
| 11.0 | `dis` | `discharge off (RELAY_CTRL_FET low, RLY_FET low)` |
| 11.1 | `en lmr 1`, `iset ma 100` (or the usual ISET), `en cos 1`, `vout 15`, `k1 1`. Cap on the posts charges. Then `ads`: SENSE+ near 15 V. Then `vout 0`, `en cos 0`. | K1 opens with EN_COS. `PWR_OUT` holds near 15 V (scope, DMM). SENSE+ from `ads` agrees. If SENSE+ reads 0 the sense lead is not on the cap: fix before 11.2. |
| 11.1b | `dis 1` with EN_COS still high (do this before `en cos 0`) | `refused: LDO on: 'en cos 0' first`. Same for `k1 0`/`vout 5` after `dis 1` (refused: discharge on). |
| 11.2 | Arm the scope single, 100 ms/div. `dis 1` | Console: `discharge on: RLY1, FET in 10 ms, stop below 0.5 V after 1 s, at most 10 s`. Scope: click, 10 ms later `PWR_OUT` falls exponentially. Tau = 94 ms +-20 % (75 to 113 ms); 15 V to 5.5 V (1 tau) in 75 to 113 ms. |
| 11.3 | Stop on the 1000 uF cap | Pulse ends at 1.0 s (minimum run; 0.5 V is reached at about 320 ms): console `discharge off: below 0.5 V, <n> ms`, n about 1000 to 1050, SENSE+ below 0.5 V. Needs the sense lead on the cap: without it the run is also 1.0 s but the 0.5 V reading proves nothing, so check `PWR_OUT` on the scope. No fault. Both pins low (`dis`). |
| 11.4 | Guard time-out. Hold the posts with the KP184 in CV at 5 V (or a bench supply at 5 V), no cap. `dis 1` | SENSE+ stays at 5 V, no early stop. After 10 s: `discharge off: time-out, 10000 ms, SENSE+ 5.0 V`. `faults` shows `discharge_timeout`. Both pins low. The source sees about 53 mA for the 10 s. |
| 11.5 | `dis 1` then `dis 0` at once, and `dis 0` mid-fall on the 1000 uF cap | `discharge off: stopped, <n> ms`. Pins low in `dis`. Fall stops on the scope. | Also a small cap (100 uF): also ends at 1.0 s with SENSE+ below 0.5 V.
| 11.5b | Auto. Cap 1000 uF at 15 V as in 11.1 but stay with EN_COS high, K1 closed. `dis auto 1`, then `en cos 0` (also try once `vout 0` first) | Console `auto discharge on`, then the same fall as 11.2 and `discharge off: below 0.5 V, <n> ms` at about 1.0 s. `dis` shows `auto on`. With `dis auto 0` the same `en cos 0` leaves `PWR_OUT` holding. A trip (for example `ovp 6`, `vout 7`) leaves its fault in `faults` and the discharge runs after it. After a reset `dis` shows `auto off`. |
| 11.6 | `dis 1`, then `en cos 1` and `vout 5` while it runs | Both refused. (Backstop: only reachable by a path that skips the console.) |
| 11.7 | Reset the board mid-discharge is not needed. Power up: `dis`, `boot` | `relay` rung PASS, path off [V by code]. |

Pass: tau within +-20 % at 11.2, stop at 1.0 s with SENSE+ below 0.5 V and no fault (11.3), time-out fault at 10 s with the posts held (11.4), no fault on 11.5. Fail: no fall, check `RELAY_CTRL_FET` high on `dis`, RLY1 coil +12V, the click, then `RLY_FET`.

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
