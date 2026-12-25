# Update, SD delivery and desktop housekeeping: report (12-21)

Built the BetterSPICE way: signed patches, one package for the desktop app and the web app on the card, the card
updated over HTTP by the desktop app or by the unit's own page. `[V]` verified by a run, `[I]` inferred.

## Commands for the UI

Tauri commands in `src-tauri` (call with `invoke` from `@tauri-apps/api/core`; argument names are camelCase on the
JS side). All errors are short sentences, shown as they are.

| Command | Args | Returns | What |
|---|---|---|---|
| `crash_state` | none | `{unclean: boolean, recording: string \| null, recordingBytes: number \| null, log: string}` | Once per start: did the last run end without closing (crash, kill, power loss), and the partial `.pacap` it was writing, if it still exists. Later calls give `unclean: false`. |
| `app_info` | none | `{app, version, engine, webview, tauri, os, configDir, logFile, recordings, unit: string \| null}` (all strings) | About box values. `engine` is the pa-wasm / workspace version, `recordings` the recordings folder. |
| `save_bytes` | `{base64: string, suggestedName?: string, filters?: {name: string, extensions: string[]}[], title?: string}` | `string \| null` | Save dialog, then writes the bytes. `base64` may be a data URL (`canvas.toDataURL()`). Returns the path; null when cancelled. |
| `csv_begin` | `{suggestedName?: string, title?: string, header: string}` | `{id: number, path: string} \| null` | Save dialog (CSV filter), creates the file, writes `header` as given (include the newline). null when cancelled. |
| `csv_append` | `{id: number, text: string}` | `null` | Appends rows as given. |
| `csv_end` | `{id: number}` | `string` | Flushes and closes; returns the path. Call it after a failure too. |
| `app_version` | none | `string` | Unchanged (now the update version, below). |

Behaviour with no command:
- The window is made hidden, put at its saved place (`%APPDATA%/PowerAnalyzer/window.json`) and then shown.
- Closing while a recording runs asks "A recording is running. Stop it and close?" (Stop and close / Cancel). Stop
  flushes the file.
- Log: `%APPDATA%/PowerAnalyzer/poweranalyzer.log` (1 MiB, then `.log.old`); panics are logged.
- `record_start` notes the file in `recording.json`, `record_stop` clears it: that is how `crash_state` knows the
  partial recording.

Update commands (used by `ui/src/update/`): `update_status`, `update_check {quiet}`, `update_install`,
`update_cancel`, `update_restart`, `unit_host`, `webapp_unit {host}`, `webapp_push {host}`; events
`update://progress {stage, done, total}` and `update://webapp {stage, file, done, total}`.

For the UI agent (files I may not edit):
- `CrashPrompt` (gap 13 UI half): call `crash_state` once at start; when `unclean`, offer the `recording` file.
- About box (gap 24 UI half): show the `app_info` fields.
- Plot export (gap 7 UI half): `save_bytes` for PNG, `csv_begin` / `csv_append` / `csv_end` for CSV.
- Help > Check for updates is in `ui/src/shell/coreCommands.ts` as `help.update` (the menu moved there from
  `Menus.tsx` while I worked; the item is the one I own). It opens `ui/src/update/UpdatePanel.tsx`.

## What was built

1. `crates/pa-update` (copy of BetterSPICE `bs-update`, renamed): patch make / read / apply with a journal and
   rollback (`patch.rs`), Ed25519 (`sign.rs`), versions, daily check schedule (`update-check.json`), `pa-patch`
   (the patch runner, also put in front of every patch so the patch runs by itself), and new:
   - `webapp.rs`: `PA.VER`, 8.3 names, reading the web app folder with every file checked.
   - `net.rs`: signed `latest.json`, package choice (patch when `min_from` is met, else setup), resumable download,
     sha256 and signature checks. `PA_UPDATE_SITE` override only for loopback addresses.
   - `unit.rs` and `pa-unit`: the card update protocol client (begin, files, commit, read back).
2. `src-tauri/src/update.rs`: the update commands above, recover at every start, restart, history file,
   unattended test mode (`PA_UPDATE_AUTOTEST`), config dir `%APPDATA%/PowerAnalyzer` (`PA_CONFIG_DIR` for tests).
3. One package for both: the install holds the SD web app in `webapp/` (bundle resource), so one patch updates the
   desktop app and the web app. After a restart on a new version the desktop offers "Update unit" when the connected
   unit's `PA.VER` is older; the panel and a pill say so.
4. `src-tauri/src/desktop.rs`: window state, log and panic hook, crash state, close prompt while recording,
   `save_bytes`, CSV writer, `app_info` (gaps 12, 13, 24 Rust half, 7 Rust half).
5. `tauri.conf.json`: version from Cargo, window built hidden, publisher, `.pacap` association, WebView2
   bootstrapper embedded, NSIS per user with the icon (gap 19, no art).
6. Web app update over HTTP: contract written in `docs/DEVICE-WEB.md`, section "Updating the web app on the card".
   `FAVICON.ICO` added to the card image (browsers ask for it, each load logged a 404).
7. `ui/src/update/`: `UpdatePanel.tsx` (mockup 09 plus the web app row), `unit.ts` (the same protocol from the
   unit's own page, files picked by hand, sha256 checked first), `state.ts`.
8. `scripts/serve-sd.mjs`: the mock unit serves as the firmware will (8.3 names, any case, types, cache rules,
   `?v=` ignored) and with `--card` runs the update endpoints on `D:/pio-build/PowerAnalyzer-app/card-sim`, port 5322.
9. `scripts/package.mjs` (UI, card image, release exe in `target-pkg`, NSIS setup, the install tree for patches),
   `scripts/release.mjs` (signed patch, setup, signed `latest.json`). `scripts/desktop.mjs` honours `PA_UI_BUILD`.
10. Dev signing key: private in `D:/pio-build/PowerAnalyzer-app/keys/dev-signing.key` only, public in `sign.rs`.

## Tests

| Test | Command (from `app/`) | Result |
|---|---|---|
| pa-update unit and integration tests | `cargo test -p pa-update --features net -j 4` | [V] 46 pass (37 + 1 + 2 + 6), rerun after the clippy fixes |
| src-tauri tests (on_screen, unclean exit, base64) | `cargo test -p poweranalyzer -j 4` | [V] 3 pass |
| Clippy | `cargo clippy -p pa-update --features net -p poweranalyzer -j 4 --all-targets` | [V] no warning (fixed: 2 in code, a type alias, test modules allow `unwrap`) |
| SD launch: page, wasm type, no failed request, no console error, demo draws | `node scripts/test/sd-launch.mjs D:/pio-build/PowerAnalyzer-app/upd/sd-0.1.0` | [V] ALL PASS on a fresh device build (48 colours, 3.3000 V, 4.18 uA). The first run failed on `/favicon.ico` 404: fixed by `FAVICON.ICO` on the card |
| Web app update over HTTP, mock unit | `node scripts/test/webapp-update.mjs <old card> <new card> D:/pio-build/PowerAnalyzer-app/target/release/pa-unit.exe` | [V] ALL PASS: types and cache, wrong sha256 refused and old app kept, abort keeps the old files, 409 for a second page, full update, commit cut halfway (mock killed) finished at the next boot, `pa-unit push` |
| Web app update from the unit's own page | `node scripts/test/webapp-browser.mjs D:/pio-build/PowerAnalyzer-app/upd/sd-0.1.0 D:/pio-build/PowerAnalyzer-app/upd/sd-0.1.1` | [V] ALL PASS: Help > Check for updates, pick files, commit, unit serves 0.1.1, reload loads the new `APP.JS`, no page error. Shots `upd/update-dialog-device*.png` |
| Desktop update end to end | `node scripts/package.mjs --version 0.1.0`, `node scripts/package.mjs --version 0.1.1 --dist <ui dist> --sd <card 0.1.1>`, then `node scripts/test/desktop-update.mjs` | [V] ALL PASS twice, logs `D:/pio-build/PowerAnalyzer-app/upd-desk-1.log` and `-2.log`: setup 0.1.0 installs silently, bad `latest.json` signature refused, patch signed by another key refused with nothing changed, patch cut halfway rolled back at the next start, real update: check, download, verify, patch, restart as 0.1.1, new web app in the install and pushed onto the mock unit, uninstall |

Card images: `upd/sd-0.1.0` from `PA_UI_BUILD=D:/pio-build/PowerAnalyzer-app/ui-upd PA_SD_OUT=... node scripts/ui.mjs device`,
`upd/sd-0.1.1` from `node scripts/test/make-webapp-version.mjs <sd-0.1.0> <sd-0.1.1> 0.1.1`.

Found and fixed on the way:
- `tauri build --config` with a `D:/...` `frontendDist` gave an exe with no UI inside and no error. package.mjs
  now builds with the verbatim `\\?\D:\...` form (as `tauri.conf.json` has it) and checks the exe holds the UI and
  says its version. desktop.mjs's `PA_UI_BUILD` override uses the same form.
- Tauri's NSIS uninstaller leaves `HKCU\Software\PowerAnalyzer\PowerAnalyzer` (the install folder) and an empty
  `HKCU\Software\Classes\.pacap` with a `_backup` value. Open: the template's own behaviour, a `NSIS_HOOK_POSTUNINSTALL`
  in a new `src-tauri/installer/hooks.nsh` can remove them. The test lists them and removes only its own; after run 2 both keys are gone [V].
- In the cut-patch case the restarted process still runs the new exe once while it rolls the files back (it logs
  `started 0.1.1 ... rolled_back=Some("0.1.1")`); the files on disk are 0.1.0 after it. Same as BetterSPICE [I].

## Owner decisions left

- **Update server URL**: `SITE` in `crates/pa-update/src/net.rs` is `https://update-server.invalid/poweranalyzer`.
  Until it is set, a check answers "No update server yet." Upload `release.mjs`'s `--site` folder there.
- **Release signing key**: `PUBLIC_KEY` in `crates/pa-update/src/sign.rs` is the dev key. Make the release key
  with `pa-patch keygen <file>` on a safe disk, put its public half there. Every build with the dev key refuses
  release patches and the other way round.
- **Icon and installer art**: `src-tauri/icons/icon.ico` and `icon.png` are placeholders; no NSIS header or sidebar
  images.
- **Code signing** of the exe and setup: none (SmartScreen will warn).

## Notes

- Version has one source: the workspace version in `Cargo.toml`, overridden by `PA_BUILD_VERSION` (package.mjs).
  `poweranalyzer.exe --version` prints it before any window.
- The test installs into `D:/pio-build/PowerAnalyzer-app/upd/desk/install` (per user, HKCU uninstall entry, start
  menu shortcut, `.pacap` association) and uninstalls at the end. The owner's `target/release/poweranalyzer.exe` was
  never touched: packages build in `target-pkg`.
- "The web app says so": the unit's own page shows its version in the Update panel; it cannot know a newer desktop
  exists, so the desktop app shows the notice when the unit is older.
- Firmware still to do (H417 owner): the endpoints in `DEVICE-WEB.md`, `FAVICON.ICO` served as `image/x-icon`.
- `scripts/pack-device.mjs.bak` is a backup from my edit of `pack-device.mjs`; delete it once reviewed.

## Left

- Firmware side of the card update (contract written, not built).
- Uninstaller hook for the two registry leftovers.
- `CrashPrompt`, About box and plot export UI halves (UI agent).

STATUS: DONE
