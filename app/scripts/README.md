# Build and release scripts

Run them from `app/`. Set the output folders as in [the app README](../README.md).

| Script | What |
|---|---|
| `ui.mjs` | Interface: `dev`, `typecheck`, `test`, `build`, `device` |
| `build-wasm.ps1`, `ensure-wasm.mjs` | Engine as WebAssembly |
| `pack-device.mjs` | Files for the unit's microSD card |
| `licences.mjs` | `LICENSES.TXT` on the card: the licences of the packages and fonts in the web app and of the libraries in the firmware |
| `serve-sd.mjs` | Mock unit on a PC |
| `desktop.mjs` | Desktop app |
| `package.mjs` | Desktop installer with the web app |
| `release-web.mjs` | GitHub release of web app and firmware. `--dry <folder>` only writes the files |
| `release.mjs` | Signed desktop update files |
| `test/` | Checks of updates and the card files |
