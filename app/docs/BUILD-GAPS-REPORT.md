# Mockup gaps, 01 to 66 (agent g, 2026-12-22)

Working copy `D:/pio-build/PowerAnalyzer-app/ag-g/app`, base `ag-base2/app`. Demo data and fake responders on 127.0.0.1
only: nothing here was tried on the unit. Each mockup was compared with the running app on the demo link.

## 1. Every screen

"In the app" means seen in the running app. "Built now" is this work. "Firmware" needs a command of section 3.

| Screen | Part | State |
|---|---|---|
| 01 live | Bars, plots, tracks, ranges, totals, dock | In the app |
| 01 | Logic lines, "Unused" pins | Firmware. The app says "No data yet" |
| 02 review | Whole record: mean, min, max, charge, energy | In the app |
| 02 | RMS, faults during record, firmware, calibration, Export, Add to report | Built now |
| 03 trigger | Trigger panel, last trigger, pulse | In the app |
| 04 sequence | Steps, preview, run, CSV | In the app |
| 04 | Step numbers, time axis, limit text, smallest step time, set step, Check with a console line | Built now |
| 05 connect | Known units, address, VISA, view only, last unit at start | In the app |
| 05 | Firmware and state of every unit a scan finds | Built now, desktop only |
| 05 | "In use, view only", "Free" | Firmware |
| 05 | USB rows | Missing: the app has no USB link yet |
| 06 fault | Banner, faults table, clear | In the app |
| 06 | Trip value, Show the moment, fault mark and trip line, Fault tile, Value column | Built now |
| 06 | "Readings during a live fault are left out of totals" | **Not built.** Totals still count them. Needs a change in the live engine |
| 06 | Faults from before the app started | Firmware |
| 07 calibrate | Points, meter reading, save | In the app |
| 07 | Auto-zero step, error in volts or amps and ppm, save step, progress, output off at the end | Built now |
| 07 | Date per range, limit per point, backup of the old table | Firmware |
| 08, 15 output | All rows | In the app |
| 09 firmware | Window, file choice, signature and image check | Built now, desktop only. File format is a proposal |
| 09 | Images on the unit, sending, progress | Firmware. Update stays off |
| 10 export | Formats, ranges, channels | In the app |
| 11 console | Console, access, agent banner | In the app |
| 12, 13, 14 | Menus, light theme, hardware | In the app |
| 14, 20 | Input source | Firmware |
| 16 measurement | Rows | In the app. Auto-zero at start: firmware |
| 16 | Readout averaging as named steps, also on right-click | Built now |
| 17 network | Rows | In the app. Link text now as the mockup |
| 18 panel | Brightness, start screen | In the app. Mirror: firmware |
| 19 storage | Card, log, log interval | In the app |
| 19 | File list, download, clip upload | Built now for the web app's own files |
| 19 | Other files, delete, eject, format | Firmware |
| 20 system | Clock, self-test | In the app |
| 20 | Settings file export and import | Built now |
| 20 | Restart, factory reset | Firmware |
| 21-brand | Brand | Waits for the owner |
| 21-setSampling | Per shown point, per saved point, disk space | Built now |
| 22, 23, 24 readouts | Layouts A, B, C | In the app |
| 25 statistics | Clear selection | Built now |
| 26 trigger and logic | Logic lines | Firmware. The app says so |
| 27 events | Range changes | In the app |
| 27 | Output on and off, limit reached, trips, samples and lost | Built now |
| 28, 29, 30 | Split views | Replaced by tabs (owner) |
| 31, 32, 33 | Docks, rails, floating panels | In the app |
| 40 to 45, 47 to 50, 52 | Selections, recordings, battery life, mini rail, monitor, log, limits, crop, history, project, theme | In the app |
| 46, 53 | Logic port, logic tracks | Firmware. The app says so |
| 51 info | Firmware, calibration, range, CV or CC | Built now, new recordings only |
| 54 notices | Lost samples, recording saved, second line | Built now |
| 55 to 66 | Laptop, setup, safety, selection tools, pulses, budget, checks, voltage, battery | In the app (`BUILD-55-66.md`) |

40 to 66: I opened selections, recordings, battery life, budget, pulses, checks, log, tracks, monitor, limits and logic
pins, and looked at the pictures of the theme page. Crop, downsample, history, project and rail I only confirmed as
commands in the source. For 55 to 66 I relied on `BUILD-55-66.md` for the rest.

## 2. What was built

- **Readout averaging**: Fastest 100 µs, Fast 10 ms, Normal 100 ms, Slow 500 ms, Slowest 1 s. In Settings and on the
  right-click menu of the big figures. The mean is over 100 µs rows of the raw samples. The old "10 µs" was never true.
- **02, 51**: RMS comes from every raw sample of the record. Files opened later say "Not in the file" for faults.
  RMS and the new header fields show "-" on old recordings.
- **04**: Check tests ceilings, the voltage trip, step time, sine and square period and the stop current. Set step 238 µV
  and 839 µA is from the signal chain note: 2.5 V / 65536 x 6.2356, and the 12-bit limit DAC.
  250 µs and 1 ms are the editor's own limits. Confirm them against the firmware.
- **05**: after the network scan each unit found is asked `*IDN?` once on port 5025. "Found" means it answered,
  "No answer" that it did not. "Free" is not claimed.
- **06**: the moment is read from the samples held. The button is greyed when they do not show the cut.
- **07**: the output goes off at Save or Stop only when points were taken. No limit is shown: none is defined.
- **09**: `.pafw` is a **proposed** format (`crates/pa-update/src/fwfile.rs`): a zip with a signed list and both images. Make one with
  `pa-patch firmware`. The app trusts the development key only. The mockup's "resumes" and "Keep the USB cable in" lines are
  left out, because nothing is sent.
- **19**: list and download come from `PA.VER`, each file checked by sha256. Upload takes `.PAV` clips only.
- **20**: export leaves out calibration, clock and network address. Import takes known settings only, turns the output
  off first, and stops at the first refusal and names it.
- **21**: free space over 2.43 MB/s. In a browser it is the browser's own quota.
- **27**: "Limit reached" comes from polling `OUTP:MODE?`. A limit shorter than the poll is missed, and the time is the poll's.
- **54**: notices for lost samples (10 s apart) and saved recordings.
- **Found and fixed**: `crypto.subtle` does not exist on a plain HTTP page, so the web app update from the unit's own page would
  have failed. `ui/src/update/sha256.ts` replaces it there. "Not built yet" on logic lines, trigger input and panel mirror now
  says "Not in the firmware yet". The Logic panel says "No logic data".

## 3. Firmware commands needed

The names are proposals. Each new group also needs its word in `SYST:CAP?`.

| Command | For | Screen |
|---|---|---|
| `SYST:FAUL:LOG?` : code, name, time, value, output | Faults from before the app started, exact value | 06 |
| `SYST:COMM:DRIV?` : 0 free, 1 this client, 2 another | "Free" and "In use, view only" | 05 |
| `CAL:DATE? LOW\|MID\|HIGH\|VOLT` | Date per range | 07 |
| `CAL:LIM? <item>,<point>` | Allowed error of a point | 07 |
| `CAL:DATA?` as a binary block, and `CAL:DATA <block>` | Backup and restore of the old table | 07 |
| `SYST:FIRM:IMAG?` : size and CRC per core | "On the unit" column | 09 |
| `POST /api/firmware/begin`, `PUT .../file/<NAME>`, `POST .../commit`, `.../abort`, `GET .../state` | Send both images, real progress, resume | 09 |
| `MMEM:CAT?` : name, size, date | Card file list | 19 |
| `GET /api/file/<path>` for logs, calibration, settings and fonts | Download | 19 |
| `MMEM:DEL "<name>"`, `MMEM:EJEC`, `MMEM:FORM` | Delete, eject, format | 19 |
| `SENS:CURR:ZERO:AUTO ON\|OFF` and query | Auto-zero at start | 16 |
| `SYST:POW:SOUR?` : USB-C PD or 24 V, volts | Input row | 14, 20 |
| `SYST:REB` | Restart | 20 |
| `SYST:FACT` (keeps calibration) | Factory reset | 20 |
| `SYST:PAN:IMAG?` as a binary block | Front panel mirror | 18 |
| Logic lines in the PAS1 stream, `DIG:THR <V>` and query | Logic lines, tracks, trigger on logic | 01, 26, 46, 53 |
| An external trigger mark in the PAS1 stream | Trigger source In | 26 |
| `OUTP:MODE:EVEN?` : count and time of limiting since the last query | Short limit events | 27 |

## 4. Open

- Totals still count readings during a live fault (06).
- No USB link, so no USB rows in Connect (05).
- The firmware session has to accept or change the `.pafw` format, and the owner has to set the release key.
- Not tried on a unit: scan, card files, clip upload, settings import, calibration, zero.
- The desktop window was not started. Its commands are unit tested or were driven with a fake desktop in the browser. The two file
  dialogs were not run.
- Lost-sample notices are unit tested only: the demo loses none.

## 5. Tests

- `ui.mjs typecheck` clean, `test` 137 of 137, `build` and `device` finish.
- Rust: `pa-update` 42, `poweranalyzer` 12 with 1 ignored, `pa-dsp` and `pa-wasm` 10, no failures.
- Browser on the demo link: averaging from the menu (layouts A, B, C and the detached bar), settings export, import and a bad file, zero and all
  17 calibration points, firmware file good and bad, scan list, sequence check, fault flow, events, clear selection,
  record, Export, Add to report. No page errors.
- Packed web app from a mock card on 127.0.0.1: file list, download with the same bytes, clip upload, wrong file refused.
- Live view, packed build, 30 s: 3595 frames, worst 16.7 ms, none over 25 ms.
- 1920, 1366 and 1024 wide, and light at 1366: nothing wider than the page. Other themes not looked at.

## 6. Mistake to know about

At about 05:46 one `typecheck` and `test` ran without `PA_UI_BUILD` and mirrored this copy over the shared build folder
`D:/pio-build/PowerAnalyzer-app/ui`. 25 newer files were removed there. All 25 are still in the G: source. The next
`scripts/ui.mjs` command from the G: app without `PA_UI_BUILD` puts them back.

## 7. Merging

New files: `diff -rq` against `ag-base2/app` lists them. Shared files changed: App, Dialogs, DockPanels, LogPanel, Notices, Readouts, RecInfo,
Review, Sequence, Settings, coreCommands, capture, notices, record, scpi, sel, stream, ui, unit, zero, demo, main, update/unit, serve-sd,
and Rust `pa-patch`, `patch`, `unit`, `lib`, `discover`, `pa-wasm`. Rebuild the engine: `pa-wasm` changed.

STATUS: DONE
