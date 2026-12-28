# Interface

The screens of the app, in TypeScript with Preact, built with Vite. The unit serves it from its microSD card.

| Path | What |
|---|---|
| `src/shell/` | Windows, panels, menus and dialogs |
| `src/state/` | What the screens hold: settings, recordings, triggers, checks, battery, sequences |
| `src/link/` | The ways to a unit, and the demo unit |
| `src/engine/` | The workers that receive the stream and compute, and the WebAssembly engine from [`../crates`](../crates/README.md) |
| `src/update/` | Updates of the web app and the firmware |
| `src/styles/` | Style sheets |
| `src/assets/` | Fonts and the built in-app guide |
| `tests/` | Tests, run with Node |
| `index.html`, `vite.config.ts` | Entry page and build settings |

Run it through `../scripts/ui.mjs`, see [the app's README](../README.md#run-and-build).
