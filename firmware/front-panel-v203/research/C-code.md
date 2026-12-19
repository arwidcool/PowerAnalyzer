# C-code research: what the V203 front-panel firmware must match and can reuse

Read-only research, 2026-12-19. Nothing flashed, no board or bench tool touched, no project file edited.
Paths: `PA` = `G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer`, `H417` = `PA/firmware/main-h417`,
`SMU` = `G:/Other computers/Main PC/Sebbe Module/SMU`.
Tags: [V] read in the file named, [I] inferred, [HW] needs a board.

## 1. The link protocol exactly as the H417 implements it

Spec file: `H417/DATA/PANEL_LINK.md` (protocol v1, "written 12-14, not run against a panel", line 3).
Code: `H417/src/board/PanelLink.cpp` (468 lines), `PanelLink.h`. Constants: `H417/include/board_config.h:697-711`.
I checked spec against code line by line: they agree, except where section 2 below says otherwise.

### 1.1 Wires and UART

| Fact | Value | Source |
|---|---|---|
| H417 port | USART2, PA2 TX (net `TX_TO_DISPLAY`), PA3 RX (net `RX_FROM_DISPLAY`), AF7 | `board_config.h:697-699`, `PanelLink.cpp:367-369` |
| V203 port | USART1: PA9 TX (`TX_TO_BOARD`), PA10 RX (`RX_FROM_BOARD`) | `PANEL_LINK.md:10-11`, `front-panel/06-electrical/KEY-MATRIX-AND-V203-PINS-SPEC.md` pin table |
| Cable | `CN5.4` = main TX to panel RX, `CN5.5` = panel TX to main RX, `CN5.7` = `INT_CH`, `CN5.2/.6/.8/.9` GND, `CN5.3` `+3.3V_MAIN` unused, `CN5.1` GND (after the locked change) | `front-panel/06-electrical/MAIN-BOARD-INTERFACE-AND-SPADE-TERMINALS.md:19-40` |
| Baud | 1 000 000, 8N1, no parity, no flow control | `board_config.h:698`, `PanelLink.cpp:371-376` |
| H417 BRR | `(HCLK + baud/2) / baud`; build asserts error in range | `PanelLink.cpp:376`, `:20` |
| V203 BRR | needs HCLK that divides 1 MHz: 125 MHz gives BRR 125 exact, 144 MHz gives 144 exact [I] | arithmetic |
| H417 RX | DMA2 ch3 circular ring of 256 B, IDLE interrupt only clears flags | `board_config.h:701,704`, `PanelLink.cpp:353-361,379-386` |
| H417 TX | DMA2 ch2, one frame at a time | `PanelLink.cpp:204-218` |
| Line idle | V203 keeps `TX_TO_BOARD` low (GPIO, 100 k pull-down + U29 buffer) and `INT_CH` high-Z until the first H417 HELLO. H417 sees a break: ignored | `PANEL_LINK.md:14-15`, `POWER-KEY-LED-CONTROLLER-SPEC.md` back-power rule 1 and 2 |

### 1.2 Frame

`0xA5 | len | type | payload (len-1 bytes) | crc_lo | crc_hi`

- SOF 0xA5 `PanelLink.cpp:24`. `len` = type plus payload, valid 1 to 32 (`CFG_PANEL_PAYLOAD_MAX` 32, `board_config.h:705`); outside that the H417 drops one byte (`:161-166`).
- Whole frame on the wire = len + 4 bytes (`:167`), max 36.
- CRC16-CCITT, poly 0x1021, init 0xFFFF, MSB first, no final xor, over `len`, `type`, payload; sent low byte first (`:69-78`, `:174-179`, `:212-214`).
- I checked the spec's two example frames with that CRC: H417 HELLO `A5 03 01 01 00 1D 1B` and panel HELLO `A5 05 81 01 01 00 01 35 94` are both correct [V by calculation].
- Resync: a bad length or CRC drops one byte and hunts the next 0xA5 (`:154-179`). A frame half there for more than 20 ms (`CFG_PANEL_PARTIAL_MS`, `board_config.h:710`) is dropped one byte (`:186-192`).
- No acknowledgements. Loss is covered by state replay (`PANEL_LINK.md:26`).

### 1.3 H417 to panel messages (what the V203 must understand)

Types `PanelLink.cpp:30`. Senders `:220-272`.

| Type | Name | Payload as sent | Code | V203 must |
|---|---|---|---|---|
| 0x01 | HELLO | `{ver=1, flags=0}` (2 B) | `:240-241`, `CFG_PANEL_VER` `board_config.h:706` | answer with panel HELLO (below). Do this on EVERY H417 HELLO, even when the V203 thinks the link is up (see 1.6) |
| 0x02 | LED | `{start=0, n=25, 25 x state}` (27 B payload) | `:248-252` | set LED i from byte start+i. State byte = mode<<4 or colour |
| 0x03 | BACKLIGHT | `{percent 0..100}` | `:253-255`, clamp `:449` | set TIM4 CH1 duty linear in percent |
| 0x04 | RTC_SET | epoch u32 LE | `:256-261` | set RTC. H417 then sends RTC_GET itself (`:261`) |
| 0x05 | RTC_GET | none | `:262-264` | answer RTC (0x85) |
| 0x06 | STATE | `{s}` 1 good, 2 going down, 3 fault | `:265-267`, `:51` | drive POWER LED / power logic |
| 0x07 | PING | none | `:268-270`, every `CFG_PANEL_PING_MS` = 1000 (`board_config.h:708`) | answer PONG |

Send order while up, one frame per pass, only when TX is idle: LED, BL, RTC_SET, RTC_GET, STATE, then PING (`:248-271`). A frame is built only from pending flags (no queue).
LED mode 0 off, 1 steady, 2 blink 1 Hz, 3 blink 4 Hz, 4 pulse. Colour 0 white, 1 red, 2 green, 3 blue, 4 yellow, 5 cyan, 6 magenta, 7 orange, 8-15 reserved. Index 0..23 key chain, 24 POWER LED (`PANEL_LINK.md:40-43`; the H417 accepts mode 0..4 and colour 0..15 from the console, `PanelLink.cpp:302`). `CFG_PANEL_LEDS` = 25 (`board_config.h:711`).

### 1.4 Panel to H417 messages (what the V203 must send)

Types `PanelLink.cpp:32`. Handler `gotFrame` `:98-142`.

| Type | Name | Payload the H417 requires | H417 behaviour | Code |
|---|---|---|---|---|
| 0x81 | HELLO | `ver, fw_major, fw_minor, flags` (n >= 4) | link Up, stores info, then queues STATE + RTC_GET (+ LED, BL if the PC or console set them). Accepted in any link state. Clears `FAULT_PANEL`. Flags bit 0 = RTC valid (only printed by the `panel` command) | `:104-116` |
| 0x82 | KEY | `id, kind` (n >= 2), kind 1 down, 2 up, 3 long, 4 repeat; other kinds ignored | pushed to `g_mailbox.keys` | `:117-121` |
| 0x83 | ENC | `delta i8` (n >= 1) | pushed as kind 5, value = signed detents | `:122-126` |
| 0x84 | POWER | `kind` (n >= 1): 1 short, 2 long, 3 release | pushed as kind 6 | `:127-131` |
| 0x85 | RTC | `valid, epoch u32 LE` (n >= 5), valid must be non-zero | sets H417 time base, `epochNow()` = epoch + millis/1000 | `:132-138` |
| 0x87 | PONG | spec: `uptime_ms u32` | any other type: payload ignored, the frame itself proves the link | `:139-140` |

- Events (everything except HELLO) are dropped unless the link is Up (`:100-102`). The panel must therefore send HELLO first and send no key events before the H417 HELLO came.
- Key ids: SOFT1..5 = 0..4, SIDE1..3 = 5..7, ENC push 8, OUTPUT 9, `.` 10, DEL 11, ENTER 12, digit d = 16+d (`PANEL_LINK.md:56-58`). The mailbox keeps 5 bits of id (`shared_mailbox.hpp`, `keyPack`), so ids to 31 fit.
- ENC: at most one frame every 5 ms, after acceleration, positive = clockwise (`PANEL_LINK.md:51`).
- The H417 does not read the `uptime_ms` of PONG or the RTC-valid bit of HELLO flags.

### 1.5 Timeouts and boot behaviour

| What | Value | Source |
|---|---|---|
| H417 HELLO period while not Up | 500 ms, first one on the first `task()` pass | `board_config.h:707`, `PanelLink.cpp:237-246,390-391` |
| H417 PING period while Up | 1000 ms | `board_config.h:708` |
| Link lost | no valid frame for 3000 ms: link Down, console "panel link lost", and `FAULT_PANEL` (code 50) only if it was up once. Severity Warn | `board_config.h:709`, `PanelLink.cpp:421-427`, `board_faults.h:27`, `v5f/board_faults.cpp:33` |
| Panel as watchdog on the H417 | no PING for 3 s: dim LEDs, keep RTC | `PANEL_LINK.md:67` [spec only, V203 side] |
| Partial frame | 20 ms | `board_config.h:710` |
| H417 boot | rung "panel link", phase Comms, Degraded (the unit boots without a panel). `begin()` opens USART2 and DMA, state Down; `verify()` reads back UE/TE/RE and RX DMA enable, prints "no panel yet" | `v5f/Ladder.cpp:113`, `PanelLink.cpp:365-407` |
| What the H417 expects at boot | nothing: panel optional (`PanelLink.h:7`). Once HELLO is answered it sends state replay (1.3) | `PanelLink.h:7`, `:108` |
| Console (bench) | `panel`, `panel led <0-24> <mode 0-4> <colour 0-15>`, `panel bl <0-100>`, `panel rtc`, `panel rtc set <unix s>`, `panel loop` | `PanelLink.cpp:298-347` |
| Loopback self test | jumper PA2 to PA3, `panel loop` plays a panel: HELLO(v1, fw 1.0, flags 1), key 3 down, encoder +2 | `PanelLink.cpp:225-236`, `PANEL_LINK.md:82-87` |

### 1.6 Behaviours of the H417 that the V203 must be written around

1. After a link loss the H417 sends HELLO every 500 ms again, and drops every non-HELLO frame (`:100-102`). A V203 that stayed alive keeps answering PONG, which is ignored. It must answer every H417 HELLO with a panel HELLO, whatever its own state.
2. A V203 that restarts sends its HELLO on its own (spec: "and again after every panel reset"). The H417 accepts it (`:104`) and replays state.
3. The 3 s limit means the V203 must send at least one valid frame per 3 s while the H417 is up. PONG on each 1 s PING does it.
4. Frames longer than 32 (len) are dropped, so one LED frame (27 B payload plus type) is the largest.
5. The H417 only parses when the ring write index moved or the partial timer ran out (`:415-419`): the V203 may send frames back to back.

### 1.7 H417 side that touches the panel board (display, only as far as the panel board)

- LCD data bus and control are on the H417, V3F owns them. The panel's RD pin is tied to +3.3 V (write-only bus) (`H417/include/LcdBus.h:13`).
- `TFT_RST` is `PIN_TFT_RST` PF13, driven by `LcdBus::reset()`, low until the driver releases it (`src/v3f/LcdBus_h417.cpp:125-126,188`). Panel spec adds a 10 k from `TFT_RST` to GND so the display stays in reset with the H417 off.
- `OE_BUF` = `PIN_OE_BUF` PF12, enable of the 74LVC16244A display buffer, idle high, V3F drives it low (`LcdBus_h417.cpp:177-181`, `board_pins.h:63`, `DATA/pin_expect.json:21`).
- `TE` = PD8, EXTI line 8, rising edge, input with pull-down (`LcdBus_h417.cpp:35,170-171`, `board_config.h:508`).
- None of this involves the V203. The V203 does not touch the LCD bus; it only drives `PWM_BACKLIGHT` (PB6, TIM4_CH1) for the LED cathode. `Mbox::kReqBl` on the H417 is the ILI9488 register 51h brightness, a different path (`shared_mailbox.hpp`, `kReqBl`).
- Panel alone with only power: no H417 means no HELLO, TE, reset or bus. The display is held in reset by its own pull-down. The V203 must run, show the POWER LED state and read keys without the link.

## 2. Gaps and TODOs on the H417 side

| # | Gap | Evidence | Effect on the V203 bring-up |
|---|---|---|---|
| G1 | The link has never run against a real panel | `PANEL_LINK.md:3` | First real traffic is the V203 bring-up. Expect to fix the spec or the H417 side |
| G2 | Nothing consumes the key events. `g_mailbox.keys` is written by V5F but no V3F or display file reads it (grep of `src/v3f`, `src/display`, `src/v5f`, `src/net`: no use of `keys`, `keyKind`) | `PanelLink.cpp:86-96`; no reader | Keys reach the mailbox only. The home screen ignores them. Test with the `panel` console counters (`keys`, `last`) |
| G3 | `s_state` is never changed: STATE 2 (going down) and 3 (fault) are never sent. There is no setter in `PanelLink.h` | `PanelLink.cpp:51,267` (only the initial 1) | The V203 gets "good" on every HELLO and nothing else. POWER-LED fault colour and the short-press shutdown handshake have no H417 source |
| G4 | No "going down" acknowledge. Power spec rule 2: V203 sends "going down", waits for the H417's acknowledgement (about 3 s), then drops `PWR_HOLD`. The protocol has only POWER (0x84) up and STATE down, no ack message | `POWER-KEY-LED-CONTROLLER-SPEC.md` firmware rule 2 vs `PANEL_LINK.md` sections 3 and 4 | Needs a decision: use STATE 2 as the ack, or add a type. Not needed for first bring-up |
| G5 | No messages for fan speed, fan tach, case NTC temperature, buzzer, input and output voltage (`IN_PSU_V`, `OUT_PSU_V`), V203 firmware version query, or a bootloader entry | `PanelLink.cpp` types 1-7 and 0x81-0x87 only; fan spec says the fan lives in the V203 | Fan, buzzer and NTC run locally on the V203 (P2). Telemetry to the PC would need new types. 0x86 is unused between RTC and PONG |
| G6 | `INT_CH` (PC3) is not configured or used by the H417 | `board_pins.h:47`; no use in code; `PANEL_LINK.md:12` "not used in v1" | V203 leaves PA15 high-Z (or low) always |
| G7 | HELLO flags (RTC valid) and PONG uptime are read by nobody | `PanelLink.cpp:105-107,139-140` | Send them anyway as specified |
| G8 | H417 HELLO `flags` byte is always 0 and the V203 ignores nothing about it | `:240` | Nothing |
| G9 | USB-PD and "going down" are not linked: POWER key kinds 1/2/3 are only events for the UI | `PANEL_LINK.md:52` | The V203 owns the on/off itself, as the power spec says |
| G10 | The H417 treats a panel that only answers PONG after the link dropped as dead (1.6 item 1) | `:100` | V203 rule, not an H417 bug: answer every HELLO |
| G11 | Spec pin-table conflict, front panel: KEY-MATRIX spec (11-23) has `KEY_ROW1` on PB0; FAN-AND-NTC spec v0.9 (11-29, netlists 11-25d and 11-26b) moves `KEY_ROW1` to PA11/PA12 and puts `NTC_TEMP` on PB0 (ADC). Not settled in the text | `KEY-MATRIX-AND-V203-PINS-SPEC.md` rows line vs `FAN-AND-NTC-SPEC.md` section 3 | Read the pin from a FRESH panel netlist (`SMU/netlists/live/Netlist_FrontPanel_V1.0_2026-11-26b.tel` is the newest on disk; memory rule: pull a fresh export from EasyEDA before relying on it) before writing `board_pins.h` for the V203 |

## 3. Project layout, build and flash recipe for the V203

### 3.1 What exists

`PA/firmware/front-panel-v203/` holds only `README.md` ("Not started... Same layout as `../main-h417`") and this `research/` folder. No platformio.ini, no src, no tools.
The CH32V203C8T6 package is on this PC: PlatformIO platform `ch32v`, board JSON `genericCH32V203C8T6` (mcu ch32v203c8t6, `rv32imacxw`, `ilp32`, 64 KB flash, 20 KB RAM, default clock `hsi+pll` 144 MHz, flags `-DCH32V203C8 -DCH32V20X -DCH32V20x -DCH32V203 -DCH32V20x_D6`, upload protocols `wch-link`, `minichlink`, `isp`, `wlink`): `~/.platformio/platforms/ch32v/boards/genericCH32V203C8T6.json`.

### 3.2 Toolchain on this PC (ls only) [V]

| Item | Where | Note |
|---|---|---|
| PlatformIO platform | `~/.platformio/platforms/ch32v` | same platform as the H417 project |
| SDK | `~/.platformio/packages/framework-wch-noneos-sdk` | has `Peripheral/ch32v20x/{inc,src}`, `Core/ch32v20x`, `Debug/ch32v20x`, `System/ch32v20x/system_ch32v20x.c`, `Startup/startup_ch32v20x_D6.S`, `platformio/ldscripts/Link_CH32V20x.ld`. Peripheral sources present: adc, bkp, dma, exti, flash, gpio, i2c, iwdg, misc, pwr, rcc, rtc, spi, tim, usart, wwdg |
| RISC-V GCC | `~/.platformio/packages/toolchain-riscv/bin/riscv-wch-elf-gcc.exe` (version 1.120200.220829, GCC 12.2.0) | the H417 `size_budget.py` already calls `riscv-wch-elf-objdump/nm` from here |
| Flash tool, OpenOCD | `~/.platformio/packages/tool-openocd-riscv-wch/bin/openocd.exe` with `wch-riscv.cfg` (single core, `adapter driver wlinke`, `transport select sdi`, speed 6000) | `wch-dual-core.cfg` is the H417 file, not for the V203 |
| Flash tool, wlink | `~/.platformio/packages/tool-wlink/wlink.exe` | alternative |
| Also present | `tool-minichlink`, `tool-wchisp` | not needed |
| Programmer | WCH-LinkE (the H417 uses it too: `platformio.ini` `upload_protocol = wch-link`, header H1) | V203 panel header: `H3.1` SWDIO PA13, `H3.3` SWCLK PA14, `H3.4` +3.3V (leave open: do not power the board from the LinkE), `H3.5` debug TX PA5, `H3.6` RST, `H3.7` debug RX PB5, `H3.8` BOOT0 (`KEY-MATRIX-AND-V203-PINS-SPEC.md`, `POWER-KEY-LED-CONTROLLER-SPEC.md`) |

Not found / not verified: no test that OpenOCD `wch-riscv.cfg` attaches to a V203 on this PC (not run, by instruction) [HW]. No V203 build has ever been made here.

### 3.3 Clock: a real gap

Panel clock is HSE 25 MHz, PLL x5 = 125 MHz (`KEY-MATRIX-AND-V203-PINS-SPEC.md` pin table, row HSE; milestone P1 "clock 25 MHz", `docs/bringup/PowerAnalyzer-SMU-Master-and-Bringup.md:400`).
- SDK default `HSE_VALUE` is 8 MHz for the D6 type (`Peripheral/ch32v20x/inc/ch32v20x.h:29-34`), overridable with `-DHSE_VALUE=25000000`.
- The platform's clock macros for ch32v20x only allow 48, 56, 72, 96, 120, 144 MHz (`~/.platformio/platforms/ch32v/builder/frameworks/common_clk_config.py`, `ch32v20x` entry), and the SDK `system_ch32v20x.c` multipliers (6, 7, 9, 12, 15, 18 on an 8 MHz crystal) give no 125 MHz and assume an 8 MHz crystal.
- So the V203 project needs its own clock bring-up (HSE on, PLL source HSE, multiplier 5, flash latency, bus dividers), written with registers and the "ready" flags polled once per `task()` pass (not a spin loop), or a documented waiver. The SDK `SystemInit` also waits on `HSE_STARTUP_TIMEOUT` in a loop; it is SDK code outside `src/` and so outside `fw_rules.py`, but a hand-written clock init in `src/` is checked.
- Peripheral limits to check against `Datasheets/MD/CH32V203DS0.md` (not read here): V203 maximum 144 MHz, ADC clock limit [I].

### 3.4 Proposed layout ("Same layout as main-h417")

Copy the structure of `H417` (AGENTS.md "Layout" table):

```
front-panel-v203/
  platformio.ini        one env: panel_v203; build_dir = D:/pio-build/PowerAnalyzer-front-panel-v203
  AGENTS.md pointer     (repo AGENTS.md already applies; add a firmware/front-panel-v203 section)
  include/              board_config.h (every constant), board_pins.h and board_pinmap.h (GENERATED), board_faults.h, board_info.h, pa_irq.h, pa_cold.h (if used), pa_age.h
  src/system/           Ladder, LadderRunner, Debug, Fmt, Fault, Console, Hal.h copied from H417 src/system (these came from the Water Meter CH32X035 project, portable), plus *_v203.* backend (tick, debug UART)
  src/board/            one module per rung: begin(), verify() reads hardware back, console commands
  src/panel/ or src/app/ App, Ladder.cpp (THE ORDER, append only), main.cpp
  ldscripts/            only if the SDK Link_CH32V20x.ld is not enough (needed later for an IAP bootloader split)
  DATA/                 PANEL_LINK.md pointer, pin_expect.json, MEMORY_MAP.md (V203: 64 KB flash, 20 KB RAM)
  tools/                fw_rules.py, fw_rules_gate.py, extra_flags.py, git_hash.py, size_budget.py (regions changed), gen_board_pins.py (panel netlist), flash_run.sh (new), serlive.py (copy)
  test/                 host tests for the CRC16, frame parser, key debounce, LED chain encoder
  research/             this folder
```

H417 files to copy as the starting point: `tools/fw_rules.py`, `fw_rules_gate.py`, `extra_flags.py`, `git_hash.py`, `serlive.py`, `gen_board_pins.py`, `size_budget.py` (edit the `CORES` table), the `[env]` block and `extra_scripts` of `H417/platformio.ini`.

### 3.5 platformio.ini sketch (not written)

```
[platformio]
default_envs = panel_v203
build_dir = D:/pio-build/PowerAnalyzer-front-panel-v203      ; owner rule: build output on D:
[env:panel_v203]
platform = ch32v
framework = noneos-sdk
board = genericCH32V203C8T6
build_flags = -DPOWERANALYZER_PANEL_V1 -DHSE_VALUE=25000000
extra_scripts = pre:tools/fw_rules_gate.py, pre:tools/extra_flags.py, pre:tools/git_hash.py, tools/size_budget.py
build_src_flags = -Wall -Wextra
upload_protocol = wch-link
debug_tool = wch-link
monitor_speed = 115200
```
`board_build.clock_source` stays out (own clock code, see 3.3). The H417 sets no `-Os` flag explicitly; `extra_flags.py` adds `-std=gnu++17 -fno-rtti -fno-exceptions -fno-threadsafe-statics -Wno-psabi`. Platform pins: use whatever `pio pkg list` shows; no pin is set in the H417 file.

### 3.6 Build

From `PA/firmware/front-panel-v203`: `pio run -e panel_v203` (H417 uses `pio run -e main_v3f`; the pre-script `tools/fw_rules_gate.py` runs `tools/fw_rules.py` first and fails the build). Output goes to D:, not the cloud-synced G: (comment in `H417/platformio.ini`: "G: makes every build ~30 s"). First clean build on this PC is the first real test of the toolchain for the V203 [HW-free, but not yet done].

### 3.7 Flash recipe and its blockers

How the H417 is flashed: only `bash tools/flash_run.sh build` (`H417/tools/flash_run.sh`): pio build, image-age check against `platformio.ini` `build_dir`, `image_pack.py` (update loader plus record), then OpenOCD `wch-dual-core.cfg` `program ... verify`, reset run, `serlive.py` reads the boot log (15 s rule). Rescue: `tools/h417_rescue.sh` (RST-pin erase through `wch_erase_rst.ps1`, known-good from `D:/pio-build/known-good`). Both are H417-only (dual-core cfg, address 0x20000, `COM17`).
For the V203 the equivalent has to be written:

1. New `tools/flash_run.sh` for the V203: `pio run`, check ELF is inside the V203 `build_dir` and newer than `src/` and `include/`, then `openocd.exe -s bin -s scripts -f wch-riscv.cfg -c init -c "halt" -c "program <elf> verify" -c "reset run" -c shutdown < /dev/null`, with `serlive.py PORT SECONDS FILE` started before the reset. Same wording as the H417 script (stdin from /dev/null, never wrap OpenOCD in `timeout`; AGENTS.md "Lock-out rescue").
2. The hook `SMU/tools/flash_guard.py` will REFUSE it as written: it refuses `openocd ... program`, `pio ... -t upload`, and `wlink`/`WCH-LinkUtility` with flash/write/program unless the command contains `flash_run.sh` with `build|build100|debug|prev|known-good` (lines 17-37). A V203 script named `flash_run.sh` in the V203 folder passes the first test; that works only because the guard matches the file name. Whether to extend the guard for the V203 needs the owner's OK [I].
3. Every flash needs the owner's OK (AGENTS.md rule, memory `smu-poweranalyzer-repo-firmware.md`). Build only until told.
4. After a flash: first serial lines within 15 s (rule in AGENTS.md and `no-blind-waits-on-board.md`); the hook `SMU/tools/hw_run_guard.py` refuses end-only captures over 30 s. Tests 5 minutes at most.
5. No V203 rescue script exists. NRST is on `H3.6`; BOOT0 on `H3.8`. WCH ROM bootloader entry (BOOT0 high plus reset) is the bench recovery per the power spec, with the instrument off.
6. Panel alone with only power: there is no H417 to power-cycle, so V203 reset/flash work does not drop any main board. Power spec rule 5 (restore `PWR_HOLD` from a backup register after a watchdog or software reset, 1 uF + 100 k bridge) matters only once the panel is on the instrument. With only 24 V (or 5 V USB) on the panel, `PWR_HOLD` (PA3) drives nothing but `Q10` on the panel [I].
7. Do not power the panel from the LinkE 3.3 V pin; leave `H3.4` open (`KEY-MATRIX-AND-V203-PINS-SPEC.md`, "Debug output").

### 3.8 Debug output for the panel-alone bring-up

- Spec: USART4 remapped, `GPIO_PartialRemap_USART4`, TX PA5 to `H3.5`, RX PB5 to `H3.7`, 115200 (milestone P1 `Master...md:196`, "debug UART on PA5 at 115200, hello once a second with `IN_PSU_V` and `OUT_PSU_V`"). The remap table is in `Datasheets/MD/CH32FV2x_V3xRM.md` Table 10-27 (SMU Datasheets folder, not opened here) [I].
- Option with no extra traces: SDI printf over SWD (`front-panel/00 - CH32 Github/EVT/EXAM/SDI_Printf`).
- DMA and `Debug::printf` machinery to copy: `H417/src/board/DebugUart.cpp`, `src/system/DbgUart_h417.cpp` (console on a UART through DMA, no blocking).

## 4. Reusable SDK examples (paths)

EVT root: `SMU/front-panel/00 - CH32 Github/EVT/EXAM` (all are MounRiver `.wvproj` with `User/{main.c,ch32v20x_it.c,...}`; the PlatformIO SDK already has the library sources, so only `User/main.c` of an example is needed).
Chip list file: `.../EVT/CH32V20x_List_EN.txt`.

| Need | Example folder |
|---|---|
| USART with DMA (link TX) | `EXAM/USART/USART_DMA` |
| USART idle-line receive (link RX, the H417 style) | `EXAM/USART/USART_Idle_Recv`, `EXAM/USART/USART_Interrupt` |
| Debug printf over a USART | `EXAM/USART/USART_Printf` |
| Debug printf over SWD | `EXAM/SDI_Printf/SDI_Printf` |
| TIM PWM (backlight 20-25 kHz, fan 25 kHz) | `EXAM/TIM/PWM_Output`, `EXAM/TIM/PWM_Phase-shifted` (reference only) |
| TIM encoder mode (TIM3, PA6/PA7) | `EXAM/TIM/Encoder` |
| TIM with DMA (SK6812 key-LED bit stream on TIM1_CH1 + DMA1 ch2) | `EXAM/TIM/TIM_DMA`; WS2812 reference: `EXAM/APPLICATION/WS2812_LED` |
| SPI with DMA (POWER LED on SPI2_MOSI) | `EXAM/SPI/SPI_DMA` |
| RTC (LSE 32.768 kHz, calendar, backup domain) | `EXAM/RTC/RTC_Calendar`, `EXAM/RTC/RTC_Calibrations`, `EXAM/BKP/BKP` (backup registers for the `PWR_HOLD` state) |
| ADC with DMA (`IN_PSU_V`, `OUT_PSU_V`, NTC) | `EXAM/ADC/ADC_DMA`, `EXAM/ADC/TIM_Trigger`, `EXAM/ADC/AnalogWatchdog` (window checks for 19.5-25.5 V) |
| EXTI (fan tach on PB9, POWER key) | `EXAM/EXTI/EXTI0` |
| Independent watchdog | `EXAM/IWDG/IWDG` |
| Low power | `EXAM/PWR/*` exists but the V203 never sleeps (power spec "V203 run rule"); `PVD_VoltageJudger` only if brown-out detection is wanted |
| SysTick (64-bit counter for the tach timestamp) | `EXAM/SYSTICK/SYSTICK_Interrupt` |
| Flash write (settings, IAP later) | `EXAM/FLASH/FLASH_Program`, `EXAM/IAP/USB_UART` (bootloader pattern; the panel spec wants a custom IAP bootloader fed from the H417 over the link) |
| CRC peripheral | `EXAM/CRC/CRC_Calculation` is CRC32, so it does not match the link CRC16-CCITT; the V203 keeps its own 16-bit routine (or a 256-entry table, under the 1 KB rule) |

Platform examples: `~/.platformio/platforms/ch32v/examples/uart-printf-none-os`, `blinky-none-os`, `adc-simple-none-os` (V203F6 envs exist in their `platformio.ini`).
H417-side reusable code (not V203 specific): `H417/src/system/` (Ladder, Console, Debug, Fmt, Fault), `src/board/PanelLink.cpp` (frame parser and CRC: the V203 side is its mirror), `tools/` listed above.

## 5. Firmware rules that the V203 build must pass

Source: `PA/AGENTS.md` (MAIN RULE, memory map, flash budget), `H417/tools/fw_rules.py`, `fw_rules_gate.py`, `size_budget.py`, and the hooks in `SMU/tools`.

### 5.1 fw_rules.py checks and whether they apply to a V203 tree

`fw_rules.py` is root-relative (`ROOT = parent of tools/`), scans `src`, `include`, `lib` for `.c .cpp .h .hpp`, skips `src/test/`, `src/boot/`, `include/soak_mailbox.hpp`, `attic/` (`fw_rules.py:9-10,92-99`). Copied into `front-panel-v203/tools/` it works unchanged, with `fw_rules_gate.py` as the pre-build script. The edit hook `SMU/tools/fw_rules_hook.py` finds `PowerAnalyzer/firmware/<project>/tools/fw_rules.py` and runs it on every edited file, so it covers the V203 tree as soon as that file exists (`fw_rules_hook.py:11-21`).

| Rule (name) | What it flags | V203 impact |
|---|---|---|
| delay | `delay`, `delayMicroseconds`, `Delay_Ms`, `Delay_Us`, `usleep`, `sleep_ms` calls (`:14`) | WCH examples use `Delay_Ms` everywhere: never copy that into `src/`. The key spec's "wait about 5 us" matrix settle must not be a delay |
| spin | empty-body `while`, `while (... status flag ...)`, `for/while ...{}`, nop loops, nop padding (`:16-25`) | The SDK's `RCC_GetFlagStatus` polling in the clock init and the example `while(USART_GetFlagStatus(...)==RESET)` TX patterns are violations. Use DMA complete and the idle interrupt |
| bitbang | `digitalWrite/Read(PIN_*_TX/_RX/CLK/SCK/SDA/MOSI/PWM/DIN/DOUT...)` and `GPIO_SetBits/ResetBits/WriteBits/ReadInputDataBit(... same names)` (`:26-29`), plus `WAVE`: `digitalWrite/GPIO_WriteBit` with `>> << ^ &1` (`:36`) | SK6812 data (LED chain, POWER LED) must be TIM1_CH1+DMA and SPI2+DMA, not GPIO writes |
| bitbang (loop) | a `for/while` header that contains a GPIO read/write call, unless the line has `[x].pin`, `kRows`, or `r.pin` (`:69-70`) | The matrix scan must be written with a row table (`kRows[i].pin`) so it is not flagged; this exemption exists in the H417 file already [V] |
| tick | any `for/while` inside a `SysTick*_Handler` or `TIM*_(IRQ)Handler` body (`:32,71-74`) | A matrix scan or LED loop in a timer handler is flagged ("polling on a tick"). One row per tick without a loop, or DMA, or an owner waiver |
| waiver | `fw-rules: allow(<rule>) <reason>` on the line or the line above, and the owner's OK (AGENTS.md) | none planned |

Not covered by fw_rules (in AGENTS.md only): "DMA for every multi-byte transfer", "data is used the moment it lands", ages through `pa_age.h`, `PA_COLD` placement, no printf family, no 64-bit division where 32 fits, the SD-card-for-assets rule (not applicable), highest quality no shortcuts.

### 5.2 V203 hardware vs the rules: three open design points (owner decisions, not mine)

1. USART1 RX and SPI2 TX share DMA1 ch5 on the V203; the key spec therefore runs USART1 RX on interrupts with the IDLE interrupt (`KEY-MATRIX-AND-V203-PINS-SPEC.md`, "DMA1 use"). That is not DMA for a multi-byte stream. The spec's own fallback is the POWER LED on TIM1_CH3N PB15 with DMA1 ch6, which frees ch5 for RX DMA. Decide before P2 [I].
2. Matrix scan: the spec's "1 ms timer interrupt, drive row low, wait about 5 us, read GPIOB" has a wait and a loop in a timer handler. A rule-clean version is one row per tick (about 200 us tick, five rows = 1 ms) or a timer-paced DMA over GPIOB (rows PB0/PB1/PB3/PB4/PB8 and columns PB10-PB14 are all on GPIOB, if the `KEY_ROW1` pin is not moved to PA11/PA12, see G11). A physical settling time is allowed as a "slower rate needing a physical reason written beside it" (AGENTS.md) [I].
3. Clock init and the RTC/IWDG/backup-domain enable sequences in the SDK poll ready flags (3.3). Written in `src/`, they need a once-per-`task()` state machine.

### 5.3 size_budget, memory map, flash budget on a V203

- `size_budget.py` hard-codes H417 regions in `CORES` (V3F code 0x20100000/64 KB, V5F ITCM 128 KB etc., `size_budget.py:20-23`). For the V203 it must be copied and the table changed to flash 64 KB at 0x08000000 (or at 0x00000000 mapped; check the SDK ld) and RAM 20 KB at 0x20000000; the 92 % limit, the const-over-1-KB limit and the 16 KB RAM-buffer limit still make sense (RAM buffer limit would be much smaller on 20 KB; set a V203 value and write the reason).
- The V203 runs code from flash (no ITCM). The H417 "hot code in RAM, PA_COLD in flash" placement does not apply; `pa_cold.h` is not needed.
- `H417/DATA/MEMORY_MAP.md` is H417-only. The rule "update MEMORY_MAP.md the same turn" needs a V203 `DATA/MEMORY_MAP.md`. The hook `SMU/tools/memory_map_hook.py:13,41` injects the H417 map for any path under `PowerAnalyzer/firmware/` (it would show the wrong chip's summary for V203 edits) [V].
- A future IAP bootloader in V203 flash (power spec rule 6) needs a flash split decision, same style as `H417/include/boot_map.h`.
- No printf family: use `Fmt`, `Debug::fixed`. No const table over 1 KB without an allow entry.

### 5.4 Other repo rules

- Never flash without the owner's OK; build only.
- Nothing is committed unless asked (this task: no commits).
- Cite nets, not designators (AGENTS.md).
- `build_src_flags = -Wall -Wextra`, no warnings from our code.
- Every constant in `board_config.h`; a number in a `.cpp` is a bug.
- Mark each claim `[V]`, `[I]`, `[HW]`.
- Headless: no windows from any command or child process; Python children `CREATE_NO_WINDOW` (memory `headless-no-popups.md`).
- Tests at most 5 minutes; known-good copy to `D:/pio-build/known-good/` after a good boot check (AGENTS.md; for the V203 a separate subfolder is needed so it does not overwrite `main_*.elf`).
- Console on the V203: only the debug UART; the big boot ladder (`Ladder`, rungs with `begin()/verify()`) is the house style for first contact, so milestone P1 maps to a short ladder (clock, pins safe, debug UART, ADC read, panel link).
- Memory notes: `smu-front-panel-power-cn5.md`, `smu-front-panel-mcu-v203.md` (V203 is also the RTC), `smu-panel-fit-ffc-120mm.md`.

## 6. Proposed module list for the V203 firmware

One line each; every module has `begin()`, `verify()` (reads hardware back) and optional console commands, in boot order (Ladder, append only).

Layer `src/system/` (copied from H417 `src/system`, V203 backend):
- `system/Ladder.*`, `LadderRunner.*`, `Console.*`, `Fault.*`, `Debug.*`, `Fmt.*`: copied, portable.
- `system/Hal_v203.cpp`: millis tick (SysTick), GPIO/AFIO helpers (like `Arduino_h417`), no delay.
- `system/DbgUart_v203.cpp`: debug UART (USART4 remap PA5/PB5, or SDI) with DMA TX.
- `system/Dma1_v203.cpp`: DMA1 channel map helper (ch2 key LEDs, ch4 USART1 TX, ch5 SPI2 TX, rest as decided).

Layer `src/board/`:
- `board/Clock.cpp`: HSE 25 MHz plus PLL x5 = 125 MHz, state machine, no spin (3.3).
- `board/Pins.cpp`: safe pin states at boot: `TX_TO_BOARD` low GPIO, `INT_CH` high-Z, `PWR_HOLD` low (cold start is OFF), LED data low, matrix rows released.
- `board/Link.cpp`: USART1 1 Mbaud, TX DMA1 ch4, IDLE-line RX, frame parser and CRC16 (mirror of `PanelLink.cpp`); HELLO answer, PONG, 3 s H417 watchdog, TX released from low only after the first H417 HELLO.
- `board/Crc16.h`: CCITT 0x1021 init 0xFFFF, host-testable (`test/`).
- `board/Matrix.cpp`: 5x5 key scan, debounce 5-10 ms, long press 600 ms, repeat, 3+ key phantom rejection; emits KEY frames.
- `board/Encoder.cpp`: TIM3 encoder mode (PA6/PA7, swapped A/B), acceleration, ENC frames at most every 5 ms.
- `board/KeyLeds.cpp`: 24 SK6812 on TIM1_CH1 + DMA1 ch2, modes off/steady/blink/pulse and the colour table.
- `board/PowerLed.cpp`: the POWER LED SK6812 on SPI2_MOSI + DMA, colour from the power-state table.
- `board/PowerKey.cpp`: PA0 key, `PWR_HOLD` PA3 logic, short/long press, input window 19.5-25.5 V and 4.5-5.5 V USB-PD standby, off in test builds, backup-register restore after IWDG/software reset.
- `board/Sense.cpp`: ADC1 + DMA, `IN_PSU_V`, `OUT_PSU_V`, NTC; analog watchdog for the windows.
- `board/Backlight.cpp`: TIM4_CH1 PWM 25 kHz on PB6, percent to duty.
- `board/Fan.cpp`: TIM4_CH2 PWM PB7, tach EXTI9 with 64-bit SysTick stamp, start kick then step down, lowest running duty about 20 %.
- `board/Buzzer.cpp`: TIM2_CH3 PWM PA2, tone patterns.
- `board/Rtc.cpp`: LSE RTC, backup registers, valid flag, RTC_SET / RTC_GET.
- `board/Iwdg.cpp`: independent watchdog, fed once per `task()` pass from a verified-alive check.
- `board/Settings.cpp`: key repeat times, defaults, small flash page (later).
- `board/Boot.cpp`: reset reason flags (power-on vs watchdog), restore rule (later: IAP loader entry).

Layer `src/panel/`:
- `panel/App.cpp`: `setup`/`loop` calling each `task()`, lap timing.
- `panel/Ladder.cpp`: the rung order (P1 rungs first: clock, pins, debug, sense, link).
- `panel/State.cpp`: link state, power state to LED colour table, STATE handling from the H417.
- `panel/main.cpp`: `__libc_init_array()` first if C++ globals are used (the WCH startup is C only on the H417; check the V203 `startup_ch32v20x_D6.S` before relying on it) [I].

Build/test support: `tools/gen_board_pins.py` (from the panel netlist), `tools/flash_run.sh`, `test/` host tests for frame parser (use the spec's two example frames as vectors), CRC, debounce, and the LED encoder.

### Suggested order for "panel alone with only power" (P1, then the first half of P2)

1. Fresh panel netlist, regenerate pin tables (G11).
2. Build a first image that only runs the clock and the debug UART: a hello line once a second, then `IN_PSU_V`, `OUT_PSU_V` reads (P1, `Master...md:196`).
3. Add safe pins, POWER LED colour from the input windows, then the key matrix and encoder with debug-UART prints.
4. Add the link in listen-only mode: `TX_TO_BOARD` stays low until a valid H417 HELLO. With no H417 connected nothing arrives; the loopback test is the pair of `PA9`/`PA10` links, or the H417's `panel loop` once the board is connected.
5. Only then LEDs chain, backlight, fan, buzzer, IWDG, RTC.

## 7. Not verified here

- The CH32V203 datasheet and reference manual (`Datasheets/MD/CH32V203DS0.md`, `CH32FV2x_V3xRM.md`) were not opened; the DMA channel map and remap facts come from the spec file that cites them.
- No fresh netlist was pulled from EasyEDA (read-only, no EasyEDA session); the newest panel netlist on disk is 2026-11-26b.
- No build, flash, or board access was done.
- Whether OpenOCD `wch-riscv.cfg` programs the V203 on this PC is untested.
- Whether the V203 `startup_ch32v20x_D6.S` runs C++ constructors was not checked.

STATUS: DONE
