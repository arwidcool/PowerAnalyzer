# Logic section: build report (agent l, 12-22)

Built to `LOGIC-FIRMWARE-SPEC.md`. Checked on the demo unit only. No instrument was contacted. The real firmware has none
of these commands yet, so nothing here is proven on hardware.

## For the merge

- **Stream header moved.** The first build put the logic mask in byte 49 and the block's offset in bytes 60 to 63, as spec
  section 7 said. Those bytes now belong to the current correction. The mask is now byte 27, the high byte of `flags`
  (bits 8 to 15). There is no offset field: the block starts at `flagsOff + count`. Flag bit 0x40 and bytes 49 to 51 and
  60 to 63 are not used by logic. A test asserts the header bytes are 0. Spec section 7 is changed to match.
- `logic` is a new optional last argument of `encodeFrame` in `ui/src/link/pas1.ts` and a new field of `Frame` in pa-proto.
- `ui/src/engine/wasm/pkg` is build output. Rebuild it after the merge.
- `cropmath.ts` copies the 64 header bytes, so bytes 49 to 51 and 60 to 63 pass through a crop unchanged.
- My copy does not have the correction or the "gaps" merge. The two together are untested.

## What was built

| Part | What it does |
|---|---|
| Lines | D0 to D7 on the plot's time axis: live, paused, recordings. Name, bus signal, level, In or Out. "To output" is its own button, then High, Low, Pulse, "To input". Pins a bus uses are locked with the reason. Port switch, "Connect 3.3 to 5.5 V to VCC_EXT.", Listen. Threshold is gone. |
| Decode | UART, I2C, SPI set-up as in the mockup, boxes under the lines, list with time, value and error, Errors filter, Copy, CSV. A click on a row moves the plot there, a double click also zooms in. Auto speed for UART. Says how many samples a bit has when that is too few. |
| Send | All settings of the spec, the speed really set, pins and wiring note, text or hex, line end, repeat, history, saved commands, log with Clear, Copy, Save. I2C scan, write, read, write then read. SPI both ways. |
| Console | `uart hello`, `i2c scan`, `i2c 3C w 00 AF`, `i2c 3C r 2`, `spi 9F 00 00`, and the SCPI itself. In its help. |
| Trigger | Logic source works: rise, fall or both of one line, at the exact sample. Only for a line in the stream. |
| Recordings | Logic samples are saved and come back. CSV has D0 to D7 (averaged rows: share of the time high). Projects keep set-up and saved commands. |
| Decoders | Rust, `pa-dsp/src/logic`, run in the lab worker. |
| Demo unit | All commands, UART loop, sensor 0x48, EEPROM 0x50 with memory, SPI flash id, bit patterns at each current peak. |

Lines outside the listened bus are not in the stream. The app reads their level 10 times a second and draws it as blue
steps. "Not sampled" on recordings.

## How it was checked

| Check | Result |
|---|---|
| pa-dsp, pa-proto, pa-wasm tests | 23, 21 and 7 pass, 0 fail, 1 ignored (the speed run below). Clippy: 0 warnings |
| Decoder tests | Waveforms from a separate generator written from the protocol definitions: speeds, phases, one-sample glitches, start in mid frame, lost samples, repeated start, long idle, wrong settings that must give errors |
| Decoder speed, release build | 1.02 s of busy 100 kHz SPI in 6.3 ms |
| Frames without the block | Same bytes as a frame written out by hand from `Usb.h` |
| Damaged frames | Six wrong lengths or offsets and a mask without a block: frame dropped and counted, next frame read |
| UI unit tests, typecheck | 153 pass, 0 fail. 0 errors |
| `build`, `device` | Both finish without errors |
| Every button of Lines, Decode, Send, Console in the browser | 40 checks pass, 0 page errors |
| Wrong settings | 9600 for a 19200 signal: framing errors. Wrong parity: parity errors. 115200: "3.5 samples a bit" |
| 3 s recording | 114 items, "wake", "AT+SEND=05", "sleep 10". At least 2155 uA under every byte, 4 uA asleep |
| CSV of it | 320,001 lines. 30 of 33 byte starts match a D7 fall, the other 3 are TX bytes on D6 |
| Project saved and reopened | Set-up, saved command and 114 items back |
| Trigger on D7 | Fall and both at the first edge of the message (0.0 us off). Rise 52.5 us later: one bit at 19200 is 52.1 us, a sample is 2.5 us |
| Nothing by itself | No send on load, on reconnect or on opening the view. Repeat ends with the link |
| Closed tab | 0 decoder runs in 1.5 s |
| Floating, rail, detached graph, view only, 5 themes | Work, pictures taken. Float, rail, detached and Light looked at |
| Recording without logic | "No logic samples in this recording." |
| Unit without DIGIO, DIGBUS, DIGLIST | Greyed, "Update the firmware." |

Pictures looked at: Lines, Decode, Send at 1920x1080 and 1366x768, Decode at 1024.

### Speed

Production builds, 1920x1080, 30 s live each, this copy against the untouched base with its old Logic tab open.

| Run | View | Frames over 25 ms | Longest | Main thread per frame |
|---|---|---|---|---|
| 1, loaded PC | Base | 0 | 14.4 ms | 5.04 ms |
| 1, loaded PC | Decode | 0 | 21.0 ms | 6.12 ms |
| 1, loaded PC | Lines | 1 | 48.8 ms | 5.42 ms |
| 2 | Base | 0 | 14.3 ms | 3.31 ms |
| 2 | Decode | 0 | 20.8 ms | 3.65 ms |
| 2 | Lines | 0 | 7.3 ms | 3.81 ms |
| 3, final build | Base | 0 | 8.7 ms | 3.73 ms |
| 3, final build | Decode | 0 | 8.8 ms | 3.88 ms |
| 3, final build | Lines | 0 | 8.8 ms | 3.90 ms |

Decode adds 0.15 to 1.1 ms per frame. The one 48.8 ms frame in Lines had no long task on the main thread. Its cause was
not found, and it did not come back in the two later runs.

## Not tested

- A real unit, a real bus, VCC_EXT, the desktop shell, the app from the SD card, browsers other than Chrome.
- The merge with the current correction and the "gaps" change.
- Decoding of recordings longer than a few seconds in the browser.

## Differences from the mockup

- Decode sits in the Logic tab behind Lines, Decode, Send, not in a tab of its own.
- UART has two pins, TX and RX. Frame, Idle level, Auto speed and Listen are added.
- Pins are drop-downs. The lower panel has its own time axis, list, Errors, Copy and CSV.
- "Example shown" is gone: the data is live or recorded.
- In a dock under 860 px the wiring note stays on top and the lower part of Send scrolls. A higher dock shows it all.

## Known limits

- Listening ends if a unit loses the capability. The traces then stop without a message of their own.
- A trigger on a line outside the stream cannot fire. The panel says so.

## Questions for the firmware

1. Header: is byte 27, the high byte of `flags`, free for good?
2. `count` odd, or a frame that starts with a current sample: the app reads `count / 2` bytes, byte k for samples 2k and 2k+1.
3. I2C address: the app sends decimal. Does the unit also take 0x? In which form does SCAN answer? The app reads both.
4. `DIG:LEV?` was the threshold voltage in the old LOGIC group and is now the levels. Does `DIG:STAT?` stay?
5. What does `DIG:LEV?` answer for a bus pin, and while listening?
6. Does `DIG:LIST` turn a bus mode off, or is it refused? Demo: turns it off.
7. Are listened pins refused as outputs? Demo: yes.
8. SPI with CS NONE: is D0 free? Demo: yes.
9. Port off: which error do DIR, PULS, MODE and LIST give? Demo: -365, "Port is off".
10. Port state at power-on? Demo: on, all inputs.
11. Limits and dividers of the SPI clock and the baud rate, so the app can say the real speed before sending.
12. Can the unit tell that VCC_EXT is missing? The app can only remind.
13. `DIG:UART:READ?` with nothing received: demo answers `0,0,`.
14. The spec reads levels 20 times a second. The app asks 10 times.

## Files

New: `crates/pa-dsp/src/logic/{mod,uart,i2c,spi}.rs`, `crates/pa-dsp/tests/logic.rs`, `crates/pa-wasm/src/logic.rs`,
`ui/src/engine/lab/logic.ts`, `ui/src/link/demologic.ts`, `ui/src/state/{logic,logicmath,logicrun}.ts`,
`ui/src/shell/{LogicPanel,LogicParts,LogicSend}.tsx`, `ui/src/shell/logicdraw.ts`, `ui/src/styles/logic.css`,
`ui/tests/logic.test.mjs`, this report.

Changed: `crates/pa-proto/src/lib.rs`, `crates/pa-dsp/src/{lib,pair}.rs`, `crates/pa-wasm/src/lib.rs`,
`docs/LOGIC-FIRMWARE-SPEC.md` (section 7), `ui/src/main.tsx`, `ui/src/engine/types.ts`,
`ui/src/engine/lab/{core,protocol}.ts`, `ui/src/engine/live/{core,protocol}.ts`, `ui/src/link/{demo,pas1}.ts`,
`ui/src/shell/{App,Console,Dialogs,LogPanel,Port,Readouts,Settings,Trigger}.tsx`, `ui/src/shell/plot.ts`,
`ui/src/state/{conlog,cropmath,pins,project,scpi,stream,trigger,unit,viewonly}.ts`.

STATUS: DONE
