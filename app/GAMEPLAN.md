# PowerAnalyzer app: game plan (2026-12-20)

Built the way BetterSPICE is built (owner 12-19, 12-20), including its WebAssembly engine.
Sources: `SMU/mockups/pc-app/ARCHITECTURE.md`, `SMU/mockups/pc-app/research/` (requirements, BetterSPICE design,
and the three structure maps `bs-structure-*.md` made 12-20).

## Two products, one tree

| | Desktop app | Web app on the unit |
|---|---|---|
| What | Tauri 2 window on the PC | Files on the unit's SD card, served by the unit over USB and Ethernet |
| Talks to | any unit, by address (`pa-link`: SCPI 5025, stream 5026) | only the unit that served it (WebSockets, `docs/DEVICE-WEB.md`) |
| Engine | `pa-wasm` in the page (same as web); native twin later for recording | `pa-wasm` in the browser, all processing there |
| Build | `node scripts/ui.mjs build`, then `tauri build` | `node scripts/ui.mjs device` -> `dist-sd/`, 8.3 names, `PA.VER` |
| UI | `ui/` (Preact, signals, BetterSPICE tokens) | the same `ui/`, mode `device` |

The page never knows which it runs in: `ui/src/link/` gives one `Link` contract (desktop, device, demo) and every
build feeds the same raw PAS1 bytes into the same engine.

## Layout (mirrors BetterSPICE)

| Path | BetterSPICE twin | What |
|---|---|---|
| `crates/pa-proto` | (frame code in bs-live) | PAS1 frames: decode, counters, encode for tests |
| `crates/pa-dsp` | `bs-engine` | the engine: convert, pair, reduce (Off/Mean/Min-max), stats, charge and energy, envelopes. Pure, no I/O |
| `crates/pa-wasm` | `bs-wasm` | engine for JS: `Processor` class, caller-owned buffers, wasm-bindgen `=0.2.129` |
| `crates/pa-link` | (link in src-tauri) | SCPI and stream over TCP, std only, no Tauri types |
| `src-tauri` | `src-tauri` | thin shell: commands, `palive` scheme, single instance |
| `ui/` | `ui/` | Preact + TS + signals, `tokens.css` and `base.css` copied as is |
| `scripts/` | `scripts/` | `build-wasm.ps1`, `ensure-wasm.mjs` (copied), `ui.mjs` (D: mirror), `pack-device.mjs` (SD card) |

Build output is on D: (`D:/pio-build/PowerAnalyzer-app/`): cargo target, the UI mirror with node_modules, dist,
dist-sd. G: holds sources only (it takes no junctions and would sync node_modules).

## Done in this groundwork

- [x] Workspace, toolchain 1.98.1, lints, profiles, target dir on D:.
- [x] `pa-proto` decoder: counters match `rawdec.rs` on the real capture `raw-14.bin` (1868 frames, 3,825,661 valid,
      3 not valid, 188,416 lost, 0 gaps, 0 resyncs).
- [x] `pa-dsp` with tests: gaps kept as gaps (owner: a fix never hides the error), min/max keeps spikes.
- [x] `pa-wasm` builds (60 KB before wasm-opt).
- [x] `pa-link` with loopback tests (no board used).
- [x] Live window from the approved mockup (board 01-live), one for one: same markup, `styles/app.css` is the
      mockup's stylesheet, plot drawing ported from its `drawPlot`. Data from the engine, settings read and set over
      SCPI (VOLT, CURR:LIM, VOLT:PROT, OUTP, OUTP:DISC, CURR:RANG:AUTO). Controls the firmware has no command for
      show their default greyed. Console dock tab sends SCPI lines. Demo link draws the mockup's signal.
- [x] Device build and SD packer (8.3 names, version file, sha256 per file).
- [x] Tauri shell crate.

## Next, in order (Claude Code time)

1. The other mockup screens, one for one, compared side by side with the board: one session per two or three screens.
   Copy `commands.ts`, `Modal`, `MenuBar`, `Toolbar`, `StatusBar`, `Palette`, `WaveView`/`plotGl` from BetterSPICE.
2. Recording: raw bytes to disk first (desktop: Rust writes the stream as it lands; web: File System Access or
   download), `.pacap` format, timed and until stopped: one session.
3. State with one `applyOps` path, undo, activity log with author (UI, CLI, MCP, agent): one session.
4. `pa` CLI, `pa mcp`, agent API on WebSocket 127.0.0.1 (port to pick, BetterSPICE uses 47800 and 47810),
   token in `%USERPROFILE%/.poweranalyzer/`: one to two sessions.
5. Native twin of the engine for long recordings (`pa-live`), identity test native vs wasm: one session.
6. Packaging: NSIS, `.pacap` file type, update (`bs-update` copy): one session.
7. Firmware side for the web app (`docs/DEVICE-WEB.md`): HTTP file server from the SD card, WebSockets for SCPI
   and stream, USB network adapter. Firmware work, own plan, under the firmware rules (DMA, no blocking).

## Open for the owner

- Calibration on the PC: the stream carries raw codes; the unit's calibration is not exported. Until it is, the
  app labels readings "Uncorrected" (ARCHITECTURE.md gap 1).
- App identifier `app.poweranalyzer.desktop` and the placeholder icon (text "PA", no logo).
- USB path to the web app: a USB network adapter (CDC-NCM) is the proposal; not started in firmware.
