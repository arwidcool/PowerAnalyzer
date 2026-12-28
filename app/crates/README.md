# Rust crates

| Crate | What |
|---|---|
| `pa-proto` | The sample stream frames (PAS1) |
| `pa-dsp` | The signal engine: conversion, statistics, integrals, envelopes, spectrum. No input or output |
| `pa-wasm` | `pa-dsp` as WebAssembly, for the browser |
| `pa-link` | Link to the unit: SCPI and the sample stream over the network |
| `pa-usb` | The unit's update loader over USB (WinUSB). Windows only |
| `pa-update` | Updates of the app and the web app on a unit |
| `pa-test` | Scripted tests: a recording judged against a file of limits |

The firmware defines the stream format, see [`Usb.h`](../../firmware/main-h417/src/board/Usb.h).
