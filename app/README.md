# App

The app runs in the browser. The unit serves it from its microSD card, over USB or Ethernet. Its engine is written in Rust and runs as WebAssembly.

The unit side is in [`../firmware`](../firmware/README.md). Scripts without the app are in [`../python`](../python/README.md).

## Folders

| Path | What |
|---|---|
| [`ui/`](ui/README.md) | The interface: TypeScript and Preact |
| [`crates/`](crates/README.md) | Rust: sample stream, signal engine, link to the unit, tests, updates |
| [`manual/`](manual/README.md) | The user manual and the guide in the app |
| `src-tauri/` | Desktop shell (Tauri) |
| `scripts/` | Build and release scripts |

## What you need

- Node.js 24
- Rust 1.98.1 with the `wasm32-unknown-unknown` target (`rust-toolchain.toml` installs both)
- Windows

## Run and build

Set these environment variables to folders for the build output, then run the commands in `app/`.

| Variable | Folder for |
|---|---|
| `PA_UI_BUILD` | The interface build |
| `PA_SD_OUT` | The files for the microSD card |
| `CARGO_TARGET_DIR` | The Rust output |

| Command | Does |
|---|---|
| `node scripts/ui.mjs dev` | Development server on port 5340. The Connect list has a demo unit with a made-up signal |
| `node scripts/ui.mjs typecheck` | Type check |
| `node scripts/ui.mjs test` | Tests of the interface |
| `node scripts/ui.mjs device` | The web app for the unit's microSD card |

The first run downloads the npm packages and builds the engine. Set `PA_UNIT` to the address of a unit to use it from the development server.

## Releases

**Help > Check for updates** in the app installs the newest [release](https://github.com/arwidcool/PowerAnalyzer/releases): web app, firmware or both.
