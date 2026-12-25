# Engine report: exact mean power (audit finding 15)

Rule: every statistic is the sum over the raw samples in range divided by their count. Gaps are excluded and counted.

## The fault
Window mean power was `sum(row mean I * row mean V) / rows` (stream.ts, capture.ts): a mean of row products of means,
unweighted, and rows with a gap were dropped whole. The live readout power was `last mean V * last mean I`. Window power
min/max was `min I * min V`, `max I * max V`.

## Changes

pa-dsp (`crates/pa-dsp/src`)
- `stats.rs`: new `Sum` (Neumaier compensated sum). `Stats::mean()` is now compensated sum / n (Welford kept for sd).
- `integrate.rs`: coulombs and joules are compensated sums of i and v*i per raw sample times the sample period.
  Fields became methods `coulombs()`, `joules()` (users: pa-wasm, `examples/scan.rs`).
- `reduce.rs`: `Block` gains `watts` (exact mean of v*i per raw sample), `watts_min`, `watts_max`, `ok` (valid samples).
  Block sums are compensated. New `Agg`: exact combination of blocks (weight `ok`) or raw points; reference for the JS.
  Off mode: power of the one kept point, `ok` 1 or 0.

pa-wasm (`crates/pa-wasm/src/lib.rs`)
- `ROW` 9 to 13: columns 0-8 unchanged, then 9 P, 10 PMin, 11 PMax, 12 N.
- `totals()` keeps indexes 0-7, adds 8 watts mean (mean of v*i), 9 valid samples, 10/11 watts min/max, 12/13 volts min/max.
  `resetTotals` clears the new stats.

UI users (only these)
- `ui/src/engine/types.ts`: `ROW = 13`, `Col` P/PMin/PMax/N, totals layout comment.
- `ui/src/state/stream.ts`: ring and `Level` store P/PMin/PMax/N (a, v, p in Float64); window and level stats are
  `sum(mean * N) / sum(N)` with compensated sums; power min/max from the row's real P extremes; rows with a gap still add
  their valid samples (column still marked as gap, plot envelope unchanged); `stats` gains `n` and `gaps`; `dur = valid samples / 400 k`.
  `readout.watts` is the row's mean of v*i, new `readout.wattsMean` (whole run, exact). Exports `KSum`.
- `ui/src/state/capture.ts`: same for `Capture.cols`; arrays P/PMin/PMax/cnt/gapN; a, v now Float64; `totals` array 16.
- `ui/tests/engine.test.mjs`: row size 13 in the existing test, one new test.
Not touched: App.tsx, Readouts.tsx, Review.tsx (they read `stats.p[0]`, `readout.watts`, totals 5/6, all still valid).
Mean current and volts over a window had the same unweighted row-mean fault and are fixed the same way.

## Numbers (synthetic record in `reduce::tests`, 40 points, 6 gaps, blocks of 4 with 1, 4 and 1 valid points)
| Method | Mean power W | Error vs true |
|---|---|---|
| true mean of v*i per valid sample | 1.099491489574003e-2 | 0 |
| mean V x mean I (old readout style) | 1.037904642092489e-2 | -5.6 % |
| mean of row (mean I x mean V) (old window) | 1.012329941022542e-2 | -7.9 % |
| unweighted mean of row P | 1.038680003647257e-2 | -5.5 % |
| engine now, blocks weighted by N (Agg) | = true | below 1e-12 |
| engine now, raw points (Agg) | = true | below 1e-14 |
On real data the error is about 1e-5 (small ripple, equal blocks); the synthetic record has strong V/I correlation to make it visible.

## Tests
- `cargo test -p pa-dsp`: 10 pass (was 5): power vs product and row means with gaps and unequal blocks, one sample,
  empty, all gaps, long-run sum (1e6 x 0.1), energy with gaps.
- `cargo test --workspace`: all pass (pa-dsp 10, pa-link, pa-proto 37, pa-update 1, others 0 failed).
- `node scripts/ui.mjs test` (wasm rebuilt): 2 pass. New: sum(row P * N)/sum(N) equals `totals()[8]` and means of I and V
  match to 1e-12 with 4 dropped samples; product of means differs; gap count equals totals gap count.
- `typecheck` clean, `build` ok, both with `PA_UI_BUILD=D:/pio-build/PowerAnalyzer-app/ui-eng`.
- `raw-14.bin`: no test or example references it; not run. `shots/read.mjs` does not exist; headless check skipped.
- Wasm rebuilt by `scripts/build-wasm.ps1` into `ui/src/engine/wasm/pkg`.

## For the UI agent
Use `readout.wattsMean` for run mean power; window `stats.p[0]` is now exact; `stats.n` and `stats.gaps` are new.

STATUS: DONE
