# Zero path review (LOW, nothing connected) - 2026-12-19

Read-only code review. Nothing built, flashed or sent to the board.

Read: `src/board/CapLogic.h` (all), `src/board/CapModel.cpp` (all), `src/board/OutCurrent.cpp` (all),
`src/board/Cal.cpp` lines 95-300 (live zero, jump side, `zeroLoadNa`), 480-660 (auto-zero), 1190-1323
(`currentUv`, `autoZero`, `zeroLearn`, `zeroStep`, `begin`, `task`), the `CFG_CAP_*`, `CFG_ZLIVE_*`,
`CFG_CAL_AZ_*`, `CFG_CAL_ZL_*` lines of `include/board_config.h`.

Not read: `Acq` (sample windows, range labelling of samples), `Setpoints::moving()`, `Relay`, `CalMath::zeroLoadNaUv`,
`Retain`, `ProtectLogic::Mean`, `test/cal_test.cpp`, the run logs. Findings that depend on them say so.

Sure-ness: **proven** = follows from the code as read; **likely** = the code allows it and it fits the symptom;
**guess** = needs a bench log to confirm.

Where the shown LOW value comes from (as read): `Cal::currentUv` = lin(raw) - `zeroLoadNa` (table + fine + `s_zlive`)
- `s_az[0]` (Cal.cpp:1200). Then `CapModel::cleanNow/clean` returns 0 with K1 open (`dead()`, CapModel.cpp:188),
otherwise `s_d.na` (the step filter) while `s_busy`, else reading - model current.

---

## 1. The idle auto-zero cancels the live zero every time the output is off. The live zero ratchets. (proven)

Cal.cpp:629-635

```cpp
const int32_t tab = zeroLoadNa(0u, rest) - zeroLoadNa(0u, CFG_CAL_AZ_IDLE_UV);
const int32_t v   = s_az[0] + (int32_t)(s_azAcc / (int32_t)s_azSteps) + tab - off * slope;
...
s_az[0] = v;
```

The readings summed in `s_azAcc` already had `zeroLoadNa` taken off, and `zeroLoadNa` includes `s_zlive[0]/256`
(Cal.cpp:273). Working it through: `s_az[0]` becomes raw_idle - table(76.9 mV) - **zlive** - slope x off.
At output on, shown = raw_V - table(V) - zlive - az: **zlive drops out exactly**. The applied zero is the idle
extrapolation, not the learned one.

Then, with K1 open, `zeroLearn` sees the miss D = (on-state draw) - (idle extrapolation) and adds it to zlive.
Next output-off (20 s rest) the idle zero takes D back out of `s_az[0]`. Next on, zlive learns D again.

Example: D = +40 nA. Cycle 1: zlive 26 -> 66, az -> -40. Cycle 2: zlive 106, az -80. After 4 cycles zlive is 186.
That is symptom 3: 26 -> 199 nA in 20 minutes, and it does not fall back with the output off (nothing learns zlive
while off: CapModel.cpp:156 needs `source`).

Symptom 2: after any output-off of more than 20 s, the zero in use with K1 closed is the idle one, off by D at every
voltage, and with K1 closed nothing corrects it. The "192 nA learned at 1 V" was not in effect if the output was off
in between [I, the session log will tell].

Smallest fix: the idle zero must not null the live zero. In `azLow` (and the first pass) add it back:
`v += s_zlive[0] / 256;` before `s_az[0] = v`. Then az holds the idle offset alone, zlive the on-state difference,
and neither undoes the other. Same check for MID/HIGH in `onAz` (they use `lin()` directly, so they are not affected).

## 2. The idle zero applies every single 50 ms mean at once, settled or not, and keeps the last one at output on. (proven)

Cal.cpp:635 `s_az[0] = v;   /* at once ... */` runs before the settle check at 639-651. Cal.cpp:518-520: when the
output comes on, `azEnd` returns early with `s_azIdle` and "the last one stays in use".

So the zero carried into the next output-on is one 50 ms mean taken at a random moment: its own noise (a few nA),
plus the give-back the model does not cover. The gate is model `back` under 10 nA (CapModel.cpp:113), but the header
of CapLogic.h:39-41 says steps down give back up to 68 % more than modelled. Example: model back -9 nA (passes),
real -15 nA: `s_az[0]` takes -6 nA, every reading after output on is +6 nA until zlive relearns it, and with K1
closed it never does.

The idle zero also re-runs every 2 s (`CFG_CAL_AZ_IDLE_MS`) for as long as the output is off, so it follows the
decaying give-back. This is the "idle auto-zero following the reading".

Smallest fix: keep the in-force `s_az[0]` until two means `CFG_CAL_AZ_APART` apart agree (write v to a candidate,
copy it at the settle point at line 652). On "output came on" keep the last settled value, not the last mean.

## 3. The held value is a mean of what was shown, so a stale hold is carried from step to step. (proven)

CapLogic.h:280-285 (`anchor`), 345 (`calmQ`), 420 and 444 (`recent`):

```cpp
ref  = mag(recent - calm) <= kCalmNa + jit() ? calm : recent;
hold = ref;
...
calmQ += ((na * 4096 - calmQ) * dt) >> kCalmShift;   // na = what was shown
recent += (na - recent) / 16;                         // na = what was shown
```

Inside an open band the shown `na` is `hold` (lines 393, 432). So `calm` and `recent` converge to `hold`, and the
next step's `anchor` takes `hold` again. In a sweep faster than the band closes (tens of seconds), the hold of the
first step is never refreshed from the measurement. Its error is carried through every following step.

How a single bad reading gets in (symptom 4): outside a ramp the "n" rule does not apply (line 431 `ramp && n < 2`),
so one reading over the band is shown nearly whole (line 436) and goes into `recent` with weight 1/16. A -2 uA
reading moves `recent` by -125 nA. If the next setpoint move starts within about 30 ms, `|recent - calm| > 100 + jit`
and `anchor` takes `recent`: the level shifts by about 100 nA or more and stays, because from then on calm and recent
follow the held value. The 100 nA threshold `kCalmNa` is why the shift is "about 100 nA".

Smallest fix: feed `calmQ` and `recent` from the measurement `q` (reading less model), not from `na`; and anchor
from `calm` only (drop the `recent` choice), or from a median of the last few readings.

## 4. In "fine" mode and inside the band, the shown value is the held value, whatever the measurement does. (proven)

CapLogic.h:313-318 (`soaked`):

```cpp
ratQ += ((part << 12) - ratQ) * dt >> sh;   // mean of (q - hold) / b
const int64_t dv = (ratQ * b) >> 24;        // = mean(q - hold)
if (d <= (uint32_t)b) return q - (int32_t)dv;   // = hold + (q - mean q)
```

The return is `hold` plus the fast noise. Any slow difference between the measurement and the held value up to the
band size is taken off as "soak". Only when the band shrinks below that difference does the value slide toward the
measurement (`q - b^2/d`).

Symptom 1 exactly: after a step the value sits at the held level (e.g. -0.16 uA from finding 3 or 5), slides to the
measurement as the band closes over tens of seconds (looks like "drifts to 0"), then shows the real zero error at
the new voltage (the zero table + one live zero, finding 8) and the model's soak miss: "drifts away again".

The filter cannot be right while the held value is wrong. Fixing 1, 2, 3, 5 makes the held value right; this logic
itself is the design (owner rule: hold the value from before the step). No separate fix.

## 5. Output off: the filter learns the capacitor's give-back as the DUT current, or is zeroed to exactly 0. (proven)

CapLogic.h:186-188 `if (!source) dq = 0;` makes `m.na` 0 with the output off, but `back` (the give-back) is not
taken from the reading in `Clean`. With the output off and OUT+ at or under 250 mV, `s_d.step` still runs
(CapModel.cpp:124-129): `q = iNa - 0` = the give-back (-87 nA at 20 s after a 15 V walk, Cal comment) goes into
`recent`, `calmQ`, `hold`. At output on, the first moving step anchors to it.

With OUT+ over 250 mV, CapModel.cpp:125 `s_d = {};` every step: `calmQ = recent = hold = 0`, `jitQ8 = 0`. At the next
output on, `anchor` holds exactly 0, whatever the zero error. That is a direct pull to 0, then a slide away as the
band closes.

Smallest fix: with the output off, pass `m.na = back` into Clean (or step Clean with `iNa - s_c.back`); on output
on, do not anchor from the off-state means: anchor from the first settled readings after the first move ends, or
mark `held = false` so the band uses the measurement until it has its own value.

## 6. Ramp: excursions of opposite sign count as one 2 ms load. (proven code; possible cause of symptom 6)

CapLogic.h:430-431

```cpp
n = d <= band ? 0u : n + 1u;
if (n == 0u || (ramp && n < 2u)) { na = hold; }
```

`n` ignores the sign. A reading over the band one way followed by one over it the other way counts as a 2 ms load,
and the second is shown (`hold + (d - off)`). A single excursion is held, so a lone -100 uA step reading can only be
shown this way if the step before it was also outside the band, of either sign.

Where such a pair can come from at a ramp edge: the model current of a step is C x (mean OUT+ of this step - mean of
the last), a 2 ms triangle kernel; the reading it is compared with (line 397) is `iNa/2 + lastNa/2`, a 2 ms boxcar.
Same centre, different shape: for a current that starts half way through a step they differ by +I/8, then -I/8 on
the next step. The band terms (`is / 1000 * pm` = 10 %, `acc / 1000 * accPm` = 30 % of the change, plus 60 uA armed
while moving) cover most of this; the first step of a change is the tight one (model 0.125 I, band term 0.04 I
plus arm, error 0.125 I). Add the INA and SAR timing against OUT+ (`Acq`, not read) and two out-of-band steps in a
row are possible.

Smallest fix: count `n` only while the sign of `e` stays the same (reset to 1 on a sign change).

## 7. A skipped step puts the whole gap's charge into one 1 ms step. (proven code, trigger not known; symptom 6 candidate)

CapModel.cpp:84-89

```cpp
s_us += dt;
Acq::Sum s[4];
Acq::takeStep(s);
if (s[3].n == 0u || dt > 50000u) { return; }   /* the next step covers the gap */
```

The samples are taken and thrown away, `lastUv` / `lastVc` stay. The next step's OUT+ difference holds the whole
gap's move, but its `dt` is 1 ms and its current samples hold none of the gap's charge. Example: OUT+ moves 2 mV in
a 5 ms gap: model current 47 uF x 2 mV / 1 ms = 94 uA in one step, measured about 0: q = -94 uA. Also the soak
branches lose the gap's time. If the stream starts or blanks at the start of a move (OUT+ channel empty for a step),
this gives a single large negative reading on a step up.

Smallest fix: on a skipped step also call `s_c.rest(uv)` style re-seed of `lastUv`, `lastVc`, `vf`, `lastVf` from the
next good step (keep the branches), and add the gap to the next step's `dt`; or do not consume the samples.

## 8. One live zero for every voltage, learned at the rest voltage with whatever soak is left. (proven, symptom 2)

Cal.cpp:114 `zeroLiveNa(uint8_t r, uint32_t) { return s_zlive[r] / 256; }` ignores the voltage. CapModel.cpp:156-157
learns `na - s_c.na` at whatever voltage the output rests at, from 5 to 60 s after a move, with a time constant of
8.2 s. It therefore takes in the table's error at that voltage plus the soak the model misses at that time (CapLogic
header: 26-68 % of the soak, tens of nA for half a minute after a 5-12 V step). It is then applied at every other
voltage with K1 closed. Bench values -96 nA at 4.87 V and -163 nA at 8.79 V with zlive learned at 1 V fit a table
shape error of about -17 nA/V against 1 V [I].

Smallest fix: learn per table segment (zlive per zero-load point, weighted by distance), or at least refuse to learn
while the model's soak band is open (`s_d.soak != 0` or `s_busy`) instead of a fixed hold time.

## 9. `recent` never closes its last 15 nA. (proven)

CapLogic.h:420 and 444 `recent += (na - recent) / 16;` Integer division truncates toward 0: when |na - recent| < 16
the update is 0. Example: na steady at -100 nA from recent 0: recent stops at -85. When `anchor` picks `recent`
(finding 3) or the band shuts (line 422 `hold = recent`), the held value is up to 15 nA off.

Smallest fix: keep `recent` in Q4 (`recentQ4 += na - recentQ4 / 16`, value `recentQ4 / 16`), or round.

## 10. Live zero starts learning on the step K1 opens; the filter is not told about K1. (likely, small)

CapModel.cpp:156 tests `!Relay::k1Closed()` with no settle time. `s_stillUs` is not reset on a relay change, so if the
output has been still, learning starts on the first step after the command, while the contacts move and the coil
current settles (5-10 ms) [I, Relay not read]. Clean gets no anchor or band on a relay change either.

Smallest fix: reset `s_stillUs` on every K1 change (or require K1 stable for `CFG_ZLIVE_HOLD_MIN_US`).

## 11. `follow()` uses a stale `refMv`. (proven, small)

CapLogic.h:407-409: `anchor()` from the "band opens by itself" path does not set `refMv`. Line 331-337 `follow` then
scales `hold` by `mv / refMv` from an older step. Example: refMv 15000 from a step long ago, now 1000 mV:
hold = ref / 15. `hold` stays scaled after the clip ends.

Smallest fix: set `refMv = mv` in `anchor()`.

## 12. Step allowance rounds down. (proven, small)

CapLogic.h:376 `mag(m.moveUv) / 1000 * b.perV[k] / 1000`: a 1.9 mV move per step counts as 1 mV, so on slow ramps
the allowance is up to half too small. Fix: `(mag(m.moveUv) * b.perV[k] + 500000) / 1000000` in 64 bits.

## 13. Off topic: `meanNa` wraps for DUT apertures over about 2.1 A, and for long busy apertures. (proven)

CapLogic.h:214-217 casts `|dq| >> 10` to 32 bits and the result to `int32_t` nA. `CapModel::clean` uses it for the
DUT charge `s_dut - m.dut` (CapModel.cpp:203), which is not bounded like the capacitor's: at 3 A it overflows within
1.5 ms of aperture, at 400 uA after 11 s. The int32 nA result itself cannot hold over 2.147 A.

---

## Symptom 5: learning counter stopped after 22 s (relay open, 1 V). Not found in the code read.

The gates in order (CapModel.cpp:156, Cal.cpp:1236-1242): `source`, `have`, `!mixed`, K1 open, `!s_moved`,
`s_stillUs >= s_holdUs`, `g_learn`, then not 3.265-3.335 V. Nothing in these files stops it for good at 1 V.
Candidates: `Setpoints::moving()` going true again and again (the one voltage nudge after settling, if it repeats,
resets `s_stillUs` each time), or OUT+ 1 ms means jumping more than 3 mV (`CFG_CAP_STILL_UV`, e.g. the disturbed
6.78 kHz state) restarting the 200 ms tail, or a range flicker making `mixed`. `cap` prints `still` and `hold`: if
`still` keeps returning to 0, it is the move or tail gate. Add a "why not learning" code to `cap` to settle it.

## Symptom 6: one -100 uA reading on the first moving step of a 0.9 V step up from 4.73 V.

Candidates: finding 6 (sign-blind `n`, possible) and finding 7 (gap step, if the stream skipped
a step at the move). Not ruled out: samples near the LOW/MID switch labelled to the wrong range (`Acq`, not read).

STATUS: DONE
