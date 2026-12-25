# Math, Measure and Spectrum tabs

Three dock tabs after Histogram. Demo data only, the instrument was never contacted. Nothing committed.

## What works
- **Math**: hand-written parser (no eval), units worked out, plain message at the field for a bad formula or a unit clash. Add, edit, show or hide, delete, up to 8 formulas, one small plot each.
- **Measure**: 10 figures for current, voltage and power, of Shown or A to B. Choose picks the rows and the duty level. Copy copies the table.
- **Spectrum**: current or voltage, Hann window, RMS per line, 50 Hz, 1 kHz or 200 kHz, log on or off, peak list, hover readout. Seconds and Hz per line are stated.
- All three work live, paused, on a recording, on a selection and from A to B. Math and Spectrum take A to B first, then the selection, then the part shown, and say which. Measure has its own switch.
- Settings are kept and saved in projects. The Analysis menu opens each tab.
- The sums run in Rust in a worker of their own. It starts with the first of these tabs and ends 20 s after the last one closes.
- Raw samples first. Without them the tab says so: averages for Math and for mean, min, max and peak to peak, "Needs raw samples" for the rest, no spectrum. No spectrum segment spans a gap.
- Spectrum uses at most the last 12 s live and the last 60 s when paused or on a recording. A shown part shorter than 4 s is extended backwards for 50 Hz and 1 kHz.
- wasm: 29,522 to 68,565 bytes (31.5 kB gzip).

## Tested, with numbers
- Typecheck clean. UI tests 85 pass, 0 fail. Rust tests 24 pass, 0 fail.
- Sines at 1000, 1001.2, 1002.5 and 1003.7 Hz with 10 Hz per line: amplitude within 0.1 %, frequency within 0.02 Hz. Parseval within 1 %.
- 250 Hz, 25 % square wave: frequency and duty. One-time-constant step: rise ln 9, settling ln 90 time constants.
- Demo signal: mean 313.5 uA, 1 Hz line 380.5 uA (brief: 379).
- **RMS of the demo is 3.27 mA, not the 3.08 mA of the brief and mockup.** Summing the pulses of link/demo.ts by hand gives 3.272 mA. The engine gives 3.278 mA over 4 s, the browser 3.27 mA.
- Browser: every button, selection by drag and saved, A to B, 6 s and 4 s recordings, paused for more than 30 s, 25 s and 40 s live windows, new link, reload, project saved to memory and opened, rail flyout, floating dock, graph in its own window. No page errors.
- Widths 1920, 1366 and 1024: no tab or button cut off. Themes dark, graphite, slate, gray and light.

## Frame times
Release build, 1920 x 1080, 30 s live per tab, two passes. "Log" is the comparison with these tabs closed.

| Tab | Frames over 25 ms, pass 1 / 2 | Longest frame, ms | Long tasks |
|---|---|---|---|
| Log | 1 / 30 | 50.1 / 58.5 | 0 / 1 (51 ms) |
| Math | 0 / 0 | 16.9 / 16.8 | 0 / 0 |
| Measure | 1 / 2 | 25.1 / 33.3 | 0 / 0 |
| Spectrum | 2 / 0 | 25.2 / 17.1 | 0 / 0 |

**The target of no frame over 25 ms was not met in every pass.** It is also missed with the tabs closed. Other agents were working on the PC, so the passes differ.
- Main thread tasks over 8 ms are nearly all the app's own animation frame, with the tabs open or closed.
- The new tabs' own main thread code, by CPU profiler on the dev build: 46 to 86 ms in 12 s, longest piece 5.7 ms (Spectrum), 3.3 ms (Math), 1.7 ms (Measure).

## Not tested
- The desktop app. Only the browser was run.
- The real instrument and real lost samples. Gaps were tested with made-up data in the unit tests.
- Saving a project through the file dialog.
- Frame times with a paused view, a recording or the detached window.

## Differences from the mockups
- R shows the last value at the right edge. The mockup shows mean V over mean I (10.52 kOhm). Mean, min and max are in the tooltip.
- Irms is hidden at first, as it has no plot in the mockup, and is drawn grey with a hollow mark.
- The formula field starts empty, with the mockup's formula as its placeholder.
- RMS of power is given. The mockup shows "-".
- Rise, fall and settling give their reason for all three channels, so the columns sit slightly further left.
- A to B is grey until there are cursors or a selection.
- The spectrum line also gives Hz per line. Axis labels carry three digits.
- The peak list is the five strongest lines, so 2 Hz is listed where the mockup has 4 Hz.
- On a narrow dock the header wraps and the panel parts stack. The header rule applies to every dock tab. At 1920 nothing wraps.

## Files
New:
- crates/pa-dsp/src: fft.rs, spectrum.rs, formula.rs, measure.rs
- crates/pa-wasm/src/lab.rs
- ui/src/engine/lab: protocol.ts, core.ts, lab.worker.ts, client.ts
- ui/src/state: formula.ts, labset.ts, lab.ts, specmath.ts, meastext.ts
- ui/src/shell: MathPanel.tsx, MeasurePanel.tsx, SpectrumPanel.tsx, labplot.ts, labspan.ts
- ui/src/styles/lab.css
- ui/tests: formula.test.mjs, lab.test.mjs

Changed, small local lines:
- crates/pa-dsp/src/lib.rs, crates/pa-dsp/src/pair.rs, crates/pa-proto/src/lib.rs, crates/pa-wasm/src/lib.rs
- ui/src/main.tsx, ui/src/shell/App.tsx, ui/src/shell/coreCommands.ts
- ui/src/state: project.ts, stream.ts, view.ts

Built: ui/src/engine/wasm/pkg (4 files). If another agent changed the Rust code too, run scripts/build-wasm.ps1 again after the merge.

STATUS: DONE
