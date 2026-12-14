# S16 USB 3.0 SuperSpeed device (F19 part 1)

Code only. Not flashed. Branch `s16-work`. Tags: [V] verified in a document or the build, [I] inferred, [HW] needs the bench.

## What was built
- `src/board/Usb.h/.cpp` (new): the USB 3.0 device. Ladder rung `usb` (Degraded, Comms, after `clock`). Console `usb`.
- `include/sections.h` (new), `ldscripts/CH32H417_v5f_shared.ld`: `PA_COLD` / `PA_COLD_DATA` put code and const data in a `.flashtext` / `.flashrodata` section that stays in flash and is never copied to ITCM (MEMORY_MAP rule 2, now in use).
- `src/board/Acq.h/.cpp`: `Acq::view()` (run id, first processed frame of the run, processed and DMA positions, drops, range, lag), `codeRing()`, `flagRing()`. `s_runId` and `s_contFrom` track where continuous data starts.
- `src/system/Console.*`: `Console::exec(line)` runs one line as if typed (USB command channel).
- `src/system/Hal.h`, `Hal_h417.cpp`: `Hal::dbgTee(fn)`, a copy of every console byte (USB reply channel).
- `include/board_config.h`: one S16 block, every constant. `include/board_faults.h`, `src/v5f/board_faults.cpp`: `FAULT_USB` 48, `FAULT_USB_LINK` 49, both warn.
- `src/v5f/App.cpp`, `src/v5f/Ladder.cpp`: console table, `Usb::task()`, the rung. One S16 block each.
- `tools/usb_test.py` (new): PC bench tool, WinUSB through ctypes, nothing to install.
- `DATA/MEMORY_MAP.md`: rule 2, USB table, open item 2.

## Device
| Item | Value |
|---|---|
| Speed | SuperSpeed only. The USB 2.0 pair is not wired to the MCU (TEST-PLAN S16, C1) |
| VID / PID | 0x1209 / 0x0001, pid.codes test pair. **OWNER: SET** `CFG_USB_VID`, `CFG_USB_PID` before release |
| Strings | maker "PowerAnalyzer" (OWNER: set), product `BOARD_PRODUCT`, serial = 96-bit chip UID in hex |
| Power | self-powered, 0 mA from VBUS |
| Driver | WinUSB, bound by the MS OS 2.0 descriptor set (BOS platform capability, vendor code 0x20, Windows 8.1 on). Interface GUID {AB3690B1-0C69-47DB-BB59-E79C17B6E569} |
| Interface 0, class 0xFF | EP 0x81 bulk IN stream (1024 B, burst 16); EP 0x02 bulk OUT commands; EP 0x82 bulk IN console text |

**NCM later.** The settings web page's CDC-NCM function goes in as interfaces 1-2 with an IAD, on EP 3/4, with a function subset in the MS OS 2.0 set so WinUSB binds only interface 0. Nothing in the code needs to move: `kCfgDesc` grows, `epInit()` enables EP3/EP4, and `serveSetup()` gets the class requests.

## Design

**Bring-up, no waits.** `begin()` sets the USBSS PLL reference to 25 MHz (only while the PLL is off) and turns the PLL on, returns WAIT. `verify()` waits for PLLRDY within the 10 ms ladder budget, then enables the USBSS, PIPE and UTMI clocks and runs the EVT init order (`linkInit`). The EVT spins on PLLRDY and on a 100 us reset delay; here both are states polled from the task.

**Link.** `USBSS_LINK_IRQHandler` is the EVT link handler without the USB 2.0 fallback: LMP exchange (port capability, port configuration response, U2 inactivity timer, U1/U2 enable), hot and warm reset, PHY register 0x12 in low-power states and 100 us after Recovery (applied from the task). Disabled or Inactive (training failed): full restart (`USB_CONTROL = FORCE_RST`, PHY and U3 link reset held 100 us, init again) after 500 ms. 5 restarts without a port configuration in between raise `FAULT_USB_LINK` once.

**Control transfers.** `USB_CONTROL.SETUP_FLOW` holds the host in flow control after each SETUP until the device sends ERDY (RM 27.2.1.1) [V doc, I behaviour]. The interrupt only copies the 8 SETUP bytes; `serveSetup()` runs from `Usb::task()` in flash. SET_ADDRESS and the status stage follow the EVT: the address is written at the status interrupt. All descriptors fit one 512 B EP0 packet, so every IN data stage is one packet. Supported: GET_DESCRIPTOR (device, config, BOS, strings), SET_ADDRESS, GET/SET_CONFIGURATION, GET/SET_INTERFACE, GET_STATUS, CLEAR/SET_FEATURE (halt, U1/U2, function suspend), SET_SEL, SET_ISOCH_DELAY, and the MS OS 2.0 vendor request. Others stall.

**Stream, zero copy.** A frame is 2048 samples: a 1024 B header packet, the 2048 codes (4 KB) straight from `s_acqRx`, the 2048 flag bytes (2 KB) straight from `s_acqFlags`. Three DMA chains on EP1 (header 1 packet, codes 4, flags 2), 7168 B per 2.56 ms = 2.8 MB/s [I from 800 kSPS]. No sample is copied. The header (`Usb::Hdr`, 64 B used) carries magic "PAS1", sequence, Acq run, first frame number, count, range and flags, lost samples since the previous frame and in total, Acq's own drops, the rate, a timestamp and the lag. While Acq is off a 64 B header alone goes out every 100 ms, so the host sees the device alive.

**Never blocks Acq.** Acq's DMA overwrites a frame 16384 frames (20.5 ms) after it. A frame is armed only with at least 4096 frames (5.1 ms) left; if the host fell behind, the task skips to the newest whole frame and counts the skipped samples (`lostGap`, `lostTotal`). The send deadline is the overwrite time less 512 frames (0.64 ms). The interrupt stamps the time each chain finishes; a frame that finished past its deadline may hold overwritten samples, so it is counted lost and the next header carries `kPrevBad`; the PC tool then drops it. Acq never waits for USB.

**Command channel.** EP 0x02 takes one packet (up to 1024 B) of lines ended by CR or LF; each line goes through `Console::exec`, exactly as if typed on the debug UART (`dis auto`, `vout 5`, `acq start`). The host waits (NRDY) until the lines are done and the endpoint is re-armed, so nothing is lost. All console output, from any source, is copied while the host has the device configured into a queue of 4 x 1023 B buffers sent on EP 0x82. Each buffer goes as a short packet, which ends the host's read. A full queue drops text and counts it (`usb`: dropped).

**`usb` command.** Link state, speed, address, configured; stream frames, KB, samples, lost, late, idle headers; commands, reply bytes, dropped; FIFO errors, lost SETUPs, unknown endpoints, restarts, hot and warm resets, port configurations.

**Faults.** `FAULT_USB` 48 (warn) is reserved for arg 1 PLL, 2 FIFO overflow, 3 SETUP lost; today these are only counted in `usb`, the ladder `FAIL` covers the PLL. `FAULT_USB_LINK` 49 (warn), arg = restarts in a row.

## Placement and sizes (owner rule 12-14)
Build against the S12 base (67664 / 107348 / 68344 B):

| Region | Before | After | Added |
|---|---|---|---|
| V5F ITCM | 67664 | 70176 | **+2512 B** |
| V5F DTCM | 107348 | 114192 | **+6844 B** |
| V5F flash image | 68344 | 74788 | **+6444 B** (of which 3.9 KB flash-only cold code and const data, the rest the ITCM copy) |
| V3F | unchanged | | 0 |

- ITCM (hot): both ISRs, link handler, endpoint reset, `phyWrite`, the stream task (`Usb::task` with `sendFrame`), plus `Acq::view`, `Console::exec`, `Hal::dbgTee`.
- Flash (`PA_COLD`): descriptors, `serveSetup`, init, restart, command parsing, the reply queue, `usb` and its text, `begin`, `verify`. All strings are `PA_COLD_DATA` arrays; the shared words ("configured", "SuperSpeed 5G") are used by both `usb` and `verify`.

**Buffers (DTCM), sized to need:**
| Buffer | Size | Why this size |
|---|---|---|
| stream samples | 0 | read in place from the Acq rings |
| `s_hdr` | 1 KB | one header packet; a full packet keeps every data frame whole packets, so a 7168 B host read is exactly one frame |
| `s_ep0` | 512 B | SuperSpeed EP0 packet; the longest descriptor is 162 B |
| `s_cmdRx` | 1 KB + 1 | one bulk packet of command lines, plus a terminator |
| `s_reply` | 4 KB | 4 x 1 KB. `help` prints about 3 KB in one pass; a single 1 KB buffer would drop most of it |

Frame size: 2048 samples is 2.56 ms of data. Bigger frames save header bytes (1 KB in 7 KB now) but a late frame then costs more samples, and the freshness window (4096 frames) must hold one frame with margin. 2.8 MB/s is about 0.6 % of what WCH reports for this USB (450 MB/s), so the header cost does not matter.

## Sources
- RM V1.7 chapter 27 (DATA/CH32H417RM.md): register map and bits for USB_CONTROL, USB_STATUS, UEP0_TX/RX_CTRL, UEP_TX_EN/RX_EN, UEPn TX/RX DMA, DMA_OFS, CHAIN_LEN, CHAIN_EXP_NUMP, CHAIN_MAX_NUMP, CHAIN_ST, TX_ST, LINK_CFG, LINK_CTRL, LINK_INT_CTRL/FLAG, LINK_STATUS, LINK_LMP_*. SDK struct offsets checked against the RM [V].
- WCH EVT `EVT/EXAM/USBSS/DEVICE/CH372Device` V1.0.4 (github.com/openwch/ch32h417, 2026-09-09): init order, PHY tuning writes (0x03=0x7C12, 0x0D=0x79AA, 0x15=0x4430, 0x13=0x0010, 0x11=0x0501, 0x12=0x67C8), the undocumented write 0xB0054000 to 0x5003C018, `LINK_U1_EXIT_CFG` at +0x34, `LINK_IE_RX_SET_FC` for chip version 3 on, LMP values, EP0 flow, chain release. [I]: WCH values not in the RM.
- USB 3.2 spec chapter 9 (descriptors, requests), 8.4 (LMP); Microsoft OS 2.0 Descriptors spec (BOS UUID D8DD60DF-4589-4CC7-9CD2-659D9E648A9F, set header, compatible ID "WINUSB", DeviceInterfaceGUIDs).

## Constants
| Constant | Value | Tag |
|---|---|---|
| `CFG_USB_PLL_REF_25M` | 0x20 (25 MHz HSE) | [V] RM RCC, SDK `RCC_USBSSPLLRefer_25M` |
| `CFG_USB_PLL_BUDGET_MS` | 10 | [I] |
| `CFG_USB_RESET_US`, `CFG_USB_RECOVERY_US` | 100, 100 | [V] EVT |
| `CFG_USB_RETRY_MS`, `CFG_USB_LINK_FAILS` | 500, 5 | [I] chosen |
| `CFG_USB_PKT`, `CFG_USB_EP0_BYTES` | 1024, 512 | [V] USB 3.2 |
| `CFG_USB_STREAM_BURST` | 16 | [V] USB 3.2 max |
| `CFG_USB_FRAME_SAMPLES` | 2048 | [I] chosen, above |
| `CFG_USB_FRESH_FRAMES`, `CFG_USB_LAP_MARGIN` | 4096, 512 | [I] chosen |
| `CFG_USB_REPLY_BUFS` | 4 | [I] chosen |
| U1 wake timer 120, filter 50 | | [V] EVT |
| BOS U1/U2 exit latency 10 us / 2047 us | | [I] EVT-like, not measured |

## Bench procedure (S16)
Board on 24 V as usual. Nothing on the output.
1. Flash the build: `bash tools/flash_run.sh build`. Boot report: rung `usb` OK, "SuperSpeed 5G, not configured" before the cable.
2. Plug a USB 3 cable from a USB 3 port (blue) on the PC to the board. Console `usb`: link U0, SuperSpeed 5G, an address, configured.
3. Device Manager: "PowerAnalyzer SMU" under Universal Serial Bus devices, driver WinUSB, no yellow mark. Expect: no driver install.
4. `python -u tools/usb_test.py info`: USB 3.00, VID 1209, PID 0001, EP0 512 B, three pipes.
5. `python -u tools/usb_test.py cmd "usb"`: the `usb` text comes back over USB.
6. `python -u tools/usb_test.py stream 5`: about 0.0006 MB/s (idle headers, 10 a second), samples/s 0.
7. `python -u tools/usb_test.py stream 10 --acq --log s16-stream.txt`: expect about 2.80 MB/s, about 800 000 samples/s, lost 0, late 0, seq gaps 0, resyncs 0, valid% near the S12 figure. One line a second.
8. Slow host check (optional): run step 7 while the PC is busy. Lost may rise; Acq `acq stats` must show no overrun from USB.
9. Unplug while streaming, plug back: `usb` shows restarts or a new configuration, Acq keeps running.

## Not verified
- Nothing has run on hardware. Every behaviour above is [HW].
- SuperSpeed only with no USB 2.0 pair: some hosts and hubs try USB 2.0 first. If step 2 shows no link, try another port and no hub.
- USBSS DMA reaching DTCM: WCH's EVT V5F project keeps its USB buffers in DTCM [I], not stated in the RM.
- Chain semantics: done is "TX_ST chains-enabled bits and INT_FLAG all clear" [I]. If the stream stops after the first frame (`usb`: frames 1), this is the place.
- Deferred SETUP through SETUP_FLOW: the EVT answers inside the interrupt; this answers from the task, typically within one main loop pass [I].
- The undocumented 0x5003C018 write and the PHY values are copied from WCH as they are.
- Cold code runs from flash with the I-cache off: slow but only in init, enumeration and the console. A flash erase (settings, S14) stalls it and would hold a control transfer until it ends.
- `Hal::dbgTee` calls into flash code on every console write; it returns at once when the host has not configured the device.
- The MS OS 2.0 set and BOS bytes were built by script and checked for length, not yet read by Windows.

## Merge notes
- Console tables: 19 of `CFG_CONSOLE_TABLES_MAX` 20 after this. Other agents add tables too.
- `Rung::Usb` is appended before `Count` in Ladder.cpp; the rung row is the last one. Other agents append there too.
- Fault table: `kS16` lookup for 48-49 after the `code < 32` check.

STATUS: DONE
