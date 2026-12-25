# Corrected live readings: what the stream header carries

Why: port 5026 and `/ws/stream` send raw codes. The unit's gain, zero and capacitor terms were only in `MEAS?`. At 5 V the
raw LOW current with only the model taken off stood at 70250 nA (RESULTS.md, raw-O2), so an uncorrected live graph is of no use in uA.

The codes stay raw and unchanged. The correction travels beside them, in header bytes that were 0, so a saved recording
corrects itself too. An old app ignores them. A new app on old firmware sees the flag at 0 and shows "Uncorrected".

State 12-22: app side built. Firmware side, first written in a private copy (`D:/pio-build/PowerAnalyzer-app/fw/stream-corr.patch`),
merged and on the unit since 12-22. `kMove`, `kSlope` and the ends: on the unit since 12-22 20:35.

## Frame header (`Usb::Hdr`, both cables)

| Bytes | Field | Meaning |
|---|---|---|
| 26, bit 0x40 | `kCorr` in `flags` | the two fields below are valid |
| 26, bit 0x80 | `kMove` in `flags` | the setpoint moved in this frame: the current is measured, but rough |
| 26, bit 0x08 | `kSlope` in `flags` | the source is on: C dV/dt of the output capacitor is still in the current. The app takes it off per sample, C times the slope of this frame's own OUT+ samples |
| 26, bit 0x04 | `kAway` in `flags` | the zero sweep runs behind the open relay (firmware m34): OUT+ in this frame is not at the posts, they have 0 V. The codes are raw. The app shows 0 V, as `MEAS?` and the panel do |
| 49..51 | `g24`, int24 little-endian | takes turns, below |
| 60..63 | `corrNa`, int32, nA | to ADD after the gain, in every range: LOW's offset less its zero, auto-zero and the capacitor's slow part. C dV/dt is not in it when `kSlope` is set. INT32_MIN: no value |
| 64..87 | `Ends`, 6 x int32 | lowest and highest OUT+ of the frame in uV, then MID's offset over LOW at each in nA, then HIGH's in nA. The app takes the value at each sample's own OUT+. Equal ends: one value. Ethernet only, header 88 B; USB stays 64 B |

`g24` by `seq`:

| `seq` | Meaning | Unit |
|---|---|---|
| odd | volts to ADD: corrected OUT+ less nominal OUT+ | uV |
| even, `(seq >> 1) & 7` = 0, 1, 2 | `Lin.dg` of LOW, MID, HIGH | 1 / 2^24 |
| 3 | MID: offset and zero, over LOW's | nA |
| 4 | HIGH: offset and zero, over LOW's | uA |
| 5 | HIGH: the knee term in full, at this OUT+ | uA |
| 6 | HIGH: the current the knee term is full from | uA |
| 7 | the output capacitor C | nF |
| 7 | spare, 0 | |

- App: `I = nominal * (1 + dg / 2^24) + corrNa + over LOW`. HIGH then adds `knee * clamp(I / kneeAt, 0, 1)`.
- `corrNa` is the mean over the capacitor model's 1 ms steps that overlap the frame, weighed by their samples.
- A range change inside a frame needs no history: the capacitor is one current, the range differences are sent on their own.
- INT32_MIN: the user hides the peak (`SENS:CURR:HIDE`). The app draws a gap, never the last value and never 0.
- A LOW or MID code under 107 is the end of the range (LOW -12.5 uA, MID -1.25 mA raw): that sample has no value. The app sees it in the code.
- A frame with `kSlope` goes out one frame later: its slope needs the voltage after it. `finish()` lets the last one out at the end of a file.
- The slope comes from OUT+ without the odd turns (`uV to add`): that calibration can jump by 2 mV while the voltage stands still (26.414). All of the slope counts, at rest too (26.413).
- LOW to MID ahead of a move charges the capacitor for 0.1 ms: `kick.rs` takes it off, only with `kMove` in this frame or the next (26.404).
- Until the build with `kMove`, a setpoint move gives INT32_MIN too.
- The frame waits for the step over its end: up to 1 ms more delay, 3 ms more from the `kMove` build on. With no step for 4.5 ms (2 ms before) it goes without `kCorr`.
- App: a frame without `kCorr` after corrected ones has no current value. After 200 in a row, or in a new run, nominal and "Uncorrected".
- A turn that does not fit in 24 bits: no `kCorr` in that frame.
- One frame is 2.56 ms. All turns are known after 33 ms.
- No filter and no hold on the samples (hard rule, 12-22).

## Test

Output on, steady load, in each range: the app's mean over 1 s against `MEAS:CURR?` and `MEAS:VOLT?` over the same second.
Pass: the difference is under the noise of two `MEAS?` readings.

## Open

Done in the app 12-22: while the current has no value (corrNa INT32_MIN) the voltage goes on, current and power show a gap, and the time is named as missing. No firmware change needed. A blank voltage sample (after the 24 V read) makes its pair "not measured"; the older voltage is not used in its place.
