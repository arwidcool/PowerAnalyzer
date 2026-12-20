# FP run log: front panel (CH32V203C8T6) alone on power

Firmware: `firmware/front-panel-v203` (plan and modules: `FIRMWARE-LIST.md`, document checks: `DATA/V203-CHECK.md`).
Panel alone: no main board, nothing on `OUT_PWR`, CN1 or the FFC. Fan and NTC later (owner 12-19).

Rules for every step:

- The owner connects; the step starts only on the owner's go. Supply off before any rewiring.
- Pass values are written here before the step runs. A miss is FAIL, fixed before the next step.
- Each test 5 minutes at most. After every flash or reset: first serial lines within 15 s, stop at the first silence.
- Flash only with the owner's OK: `bash tools/flash_run.sh build COMx` in the panel folder.
- Results into this log, RESULTS.md, WORKLOG and NUMBERS the same turn.
- `[V]` measured, `[I]` inferred, `[HW]` needs a board measurement.

## Bench setup

| Item | Setting |
|---|---|
| Supply | + to the `IN PWR` tab, - to panel GND (H3.2). No reverse-polarity protection: check twice. Which supply: owner (the KORAD is on the main board) |
| Start | 12 V, 50 mA limit. 21 V from step FP.4. 0.3 A only for the key LEDs (FP.9) |
| WCH-LinkE | H3: SWDIO 1, GND 2, SWCLK 3, RST 6. **Never H3.4** (the panel's own 3.3 V) |
| Debug UART | LinkE RX to H3.5 (`DEBUG_TX`), LinkE TX to H3.7 (`DEBUG_RX`), 115200. COM port: owner |
| Meter | Keithley 2000, DC volts, filter off |
| Before power | `LCD_IM2/IM1/IM0` links = 0 1 1 only (both links of a pair short 3.3 V) |

## Plan

| Step | What | Probe / command | Expect | Result |
|---|---|---|---|---|
| FP.1a | Input current, no firmware | supply reading, 12 V | under 50 mA, steady [I] | |
| FP.1b | `+3.3V_AON` | Keithley | 3.30 V +-3 % [I] | |
| FP.1c | `PWR_HOLD`, switched output | Keithley on PA3 and on `OUT_PWR` | low, output 0 V | |
| FP.2 | Debugger contact, read only | OpenOCD `init`, read the chip ID, no flash | a CH32V203 answers | |
| FP.3a | First flash (owner's OK) | `flash_run.sh build COMx` | boot table within 15 s, `pins safe` PASS, `clock` PASS | |
| FP.3b | Clock | `clock` | SYSCLK 125 MHz, HSE ready, PLL locked, CSS on. Clean text at 115200 proves the clock | |
| FP.3c | Safe pins | `pins` + Keithley on `PWR_HOLD`, `TX_TO_BOARD` | every pin as its table row; both low | |
| FP.3d | Resets | power cycle; `reboot`; LinkE reset | power cycle: off. `reboot`: `PWR_HOLD` kept. Pin reset: off | |
| FP.4 | Sense | ADC on `IN_PSU_V`, `OUT_PSU_V` vs Keithley, 12 V then 21 V | reading = input x 0.0909, within 1 % [I] | |
| FP.5 | POWER key | short press on, long press 4 s off | `PWR_HOLD` high, `OUT_PWR` follows the input; off after 4 s | |
| FP.6 | POWER LED | input 5 V / 12 V / 21 V, on and off | yellow 5 V, red out of window, blue good and off, green on | |
| FP.7 | Key matrix | press every key | each key id once, no phantom keys | |
| FP.8 | Encoder | turn both ways, push | signed detents, push event | |
| FP.9 | Key LEDs | light 0..23 in turn, 0.3 A limit | each LED in its place, right colour, chain current under 0.5 A | |
| FP.10 | Buzzer | `beep` | tone | |
| FP.11 | Backlight | PWM on `PWM_BACKLIGHT`, scope | 25 kHz, duty follows the percent; off at reset | |
| FP.12 | RTC | set time, power cycle with the cell in | time kept | |
| FP.13 | Link | 3.3 V USB-serial at 1 Mbaud on CN1.4 / CN1.5 as the H417 | HELLO answered, PING / PONG, CRC good | |
| FP.14 | Watchdog, saved settings | forced reset; setting change, reset | `PWR_HOLD` kept; setting kept | |

Later (owner 12-19): fan and tach, NTC.

## Results

| Step | Measured | Result | Date |
|---|---|---|---|
| | Firmware built (commit d26e8b1), not flashed | | 12-19 |
| FP.2 try 1 | Panel powered from LinkE 2's 3.3 V, no 24 V or 5 V. LinkEs: H417 = 818B8F060626 (COM17, bus 3 port 3-2), panel = 66428F06EBDF (COM7, bus 4 port 2-2-1-3), by PnP parent. OpenOCD `wlink_set_index 0`, `init`, `exit`: WCH-LinkE RV 2.18, **2 harts, misa 0x40901127 = the H417**, not the panel | VOID: wrong probe. OpenOCD's index order is not libusb's list order. No reset, halt or flash sent | 12-19 23:31 |
| FP.2 | Only the panel LinkE plugged in (owner). OpenOCD `init`: WCH-LinkE RV 2.18, 1 hart, misa 0x40901105 (RV32IMAC, no FPU = QingKe V4B). Read with halt / resume: chip ID 0x1FFFF704 = 0x20310500 (SDK `ch32v20x_dbgmcu.c`: CH32V203C8T6 = 0x203105x0), flash size 0x1FFFF7E0 = 0x0040 (64 KB), UID 9B80ABCD 060CBEBF, flash at 0 = 0xE339E339 (erased, RM) | **PASS** [V]: the V203 answers, right part, blank | 12-20 |

| FP.3a try 1 | First flash, Verified OK. Console on COM7 at 115200 from the first line. `clock` FAIL at 49.7 ms, "no detail"; `clock` command after: HSE ready, PLL locked, still on HSI | FAIL: firmware. The 50 ms budget also covered draining the boot banner (~500 B, ~45 ms at 115200) before the baud change; verify() wrote no words while waiting | 12-20 |
| FP.3a try 2 | Crystal and PLL own 50 ms limit in verify(), rung budget + full-ring drain, every wait step names itself | PASS, but clock rung 82.8 ms (owner: too slow) | 12-20 |
| FP.3a | Console DMA held for the switch (`DbgUart::pauseTx`: DMA requests off, 3 byte times, new divider, DMA resumes), no banner drain | **PASS** [V]: after flash clock 4.7 ms (HSE ready 4 ms), boot 5.9 ms; 8 `reboot`s: clock 2.7 ms every time (HSE ready 2 ms), boot 3.9 ms, 0 bad characters across the switch | 12-20 |
| FP.3b | `clock` | **PASS** [V]: SYSCLK 125 MHz, PCLK1 62.5, PCLK2 125, HSE ready, PLL locked, CSS on, tick polled 0; faults none | 12-20 |
| FP.3c | `pins` | 28 pins in their table modes; outputs 0; columns pulled up read 1; released rows (open-drain high = off) float: ROW2 reads 1, others 0 [I], checked in FP.7. Keithley spot checks on `PWR_HOLD`, `TX_TO_BOARD` not done yet | PASS by firmware, meter check open | 12-20 |
| FP.3d | `reboot` x9: reset SOFTWARE, `PWR_HOLD` off kept (was off). OpenOCD reset: SOFTWARE. Power cycle and the LinkE RST pin not tried yet | partial | 12-20 |
| FP.3d power cycle | LinkE 3.3 V off (OpenOCD `pow3v3 off` + `init`: examine failed, panel dead), 2 s, on (`pow3v3 on`): `reset POWER-ON`, `pins safe` OK 1.2 ms, PWR_HOLD off (POWER-ON reset), clock OK 4.7 ms (HSE ready 4 ms), **BOOT PASS 5.9 ms**, faults none (`serlive` capture) | **PASS** [V]. Cold HSE start 4 ms, warm 2 ms | 12-20 |
| FP.7/8 code | Matrix (one row per 1 ms tick from the tick hook, 5 ms scan, 10 ms debounce, phantom rule over 2 keys, long 600 ms, repeat 400 then 50 ms, ids per PANEL_LINK.md) and Encoder (TIM3 encoder mode, capture interrupt per edge, 4 counts a detent [I], direction -1 [I], acceleration x2 under 40 ms and x4 under 15 ms, report every 5 ms at most). Flashed 12-20 05:42 (owner: flash now, test tomorrow): BOOT PASS 5.9 ms, 4 rungs, `keys` OK (no column low with rows released), `encoder` OK (A 1, B 1). Idle: 200 scans/s, 0 events, 0 ghost scans in 5 s | code and boot only. **Key and encoder test tomorrow**: press every key (id, down/up/long/repeat), turn both ways (counts a detent, direction), push | 12-20 |
| FP.7 POWER key | POWER key (PA0, own pin) added to the key scan: read every 1 ms, 10 ms debounce, down / up / long (600 ms), no repeat; report only, `PWR_HOLD` not switched. Flashed 12-20 06:01: BOOT PASS 5.9 ms, `keys` shows POWER up, 0 events idle | press test by the owner | 12-20 |
| FP.7 hardware scan | Owner 12-20: the CPU tick scan broke the MAIN RULE; redone. TIM2 2.7 kHz steps, DMA ch2 (TIM2_UP) writes GPIOB rows to BSHR, DMA ch7 (TIM2_CH4, 7/8 of the step) reads GPIOB INDR, half/complete interrupt debounces each scan (5 scans = 9.3 ms). ROW1 (PA11) held low (owner's choice: no third DMA channel), step 0 reads the SOFT keys. POWER key on EXTI0, edge per press/release. Flashed 06:14: BOOT PASS 5.9 ms, `keys` rung TIM2 + DMA ch2/ch7; idle about 540 scans/s (2058 at about 3.8 s after boot), 0 events, 0 ghost, POWER up, 0 edges | key press test by the owner. Limit: while a SOFT key is held, keys below it in its column are not seen | 12-20 |
| FP.7 scan on TIM1 | Owner 12-20: scan must not share TIM2 with the buzzer. Moved to TIM1 (CC1 -> DMA ch2 rows, CC2 -> DMA ch3 columns, no TIM1 output, MOE off); LED frames will borrow TIM1 + ch2. Build clean, fw_rules clean, RAM 5,392 B. Not loaded: the panel debugger was not on USB at 06:40, board keeps the 06:14 TIM2 build | load when the debugger is back, then boot check and key press test | 12-20 |
| FP.7 scan on TIM1, flashed | 12-20 16:47 build a227eef: BOOT PASS 6.0 ms; keys rung 'TIM1 + DMA ch2/ch3'; idle 1704 scans in 3.3 s (about 540/s), 0 events, 0 ghost | key press test by the owner | 12-20 |
| FP.10 buzzer module | TIM2 CH3 PWM, CC4 -> DMA ch7 burst loads ATRLR + CH3CVR every period, half buffers refilled in the DMA interrupt (glides, fades). Build 16:48: BOOT PASS 6.0 ms, 5 rungs. `tone 2700 2000` mid-tone: ARR 11573 (2700.0 Hz), CH3 5704 (49 % duty) [V]; stops by itself (idle, CH3 0) [V]. Jingles 1-4 played 16:48:43-16:49:00. Sound not heard by me: owner to say which jingle | owner picks the jingle | 12-20 |
| FP.10 jingle round 2 | Owner: jingle 1 good, too fast, wants slower and more swooshing. Added 5 (notes 240 ms, glide 180 ms, from a B5 pickup, 2.4 s) and 6 (320 ms, glide 260 ms, 3.1 s). Build 16:50 BOOT PASS 6.0 ms; played 1, 5, 6 at 16:50:44-16:50:57 | owner picks | 12-20 |
| FP.clock 100 MHz | HSE 25 MHz x4 = 100 MHz (was x5 = 125): ADC clock /8 = 12.5 MHz under the 14 MHz limit, USART1 1 Mbaud BRR 100 exact. Boot: 'HSE 25 MHz x4 = 100 MHz, HSE ready 4 ms'; `clock`: SYSCLK 100000000, PCLK1 50000000, PCLK2 100000000 [V] | | 12-20 |
| FP.9 key LEDs + POWER LED | TIM1 sends SK6812 frames between key scans (CH1 PA8 by DMA ch2, CH3N PB15 by DMA ch6), restarts the scan in the frame-end interrupt. Pulse animation: 30.0 frames/s in 3 runs of 2 s, 0 when idle; key scan 538.5-538.9 scans/s while animating, 540.2 idle [V]. LEDs lighting not seen (no eyes on the board) | owner looks: `led walk`, `led all cyan pulse` | 12-20 |
| FP.4 sense | ADC1 injected group IN1 IN4 IN8 VREFINT on TIM1 CC4. First build: 0 groups: the CC4 trigger needs CC4E (frozen mode and PWM2 alone gave nothing); with CC4E: 2.7 k groups/s, VDDA 3240 mV, IN_PSU_V 2464 mV (class 'bad'), OUT_PSU_V 55 mV [V] | IN_PSU_V vs a DMM | 12-20 |
| FP.5/6 power key + POWER LED | POWER short press switches on only in the input windows, long 4 s off, going-down waits 3 s for STATE 2. POWER LED red with the 2.46 V input reading [V]; key not pressed (owner away) | owner presses, input 5 / 24 V | 12-20 |
| FP.14 RTC | LSE started, `rtc set` and link RTC_SET set it, counts 1 s, valid flag in BKP DATAR2 kept over a watchdog reset (1797800001 -> 1797800014 after the reset) [V] | coin cell + power cycle | 12-20 |
| FP.16 watchdog | First build wrote DBGMCU_CR (CSR 0x7C0) to stop the IWDG under the debugger: board silent (bisected: without the watchdog rung it boots). CSR write removed; the flash script now resets into halt before programming. `wdt hang`: WATCHDOG reset, BOOT PASS 4.2 ms, RTC kept [V] | PWR_HOLD kept over it: needs the instrument on | 12-20 |
| FP.15 link | USART1 1 Mbaud, DMA ch4/ch5, frames parsed in the DMA half/full and line-idle interrupts. Console inject (TX pin kept low): junk + A5 A5 + HELLO resynced, answer `A5 05 81 01 00 01 01 34 90` byte-exact to the spec CRC; BACKLIGHT 30, STATE 1, LED (red steady, green blink, blue pulse), RTC_SET applied; RTC_GET answer and PONG CRC good; bad CRC and bad length counted; link watchdog dropped the link after 3 s [V] | real H417 on CN1 | 12-20 |
| FP.12/13 fan + NTC | TIM4 CH2 25 kHz + 200 ms kick, tach EXTI9 median of 4, AUTO 35-60 C; fan runs only with the instrument on. NTC reads Q16 57802 = 73 kOhm: -14.3 C as 10 k B3950, so the fitted NTC is not 10 k (silk says 100K) or not fitted. Tach input counted 296 noise edges with the fan stage unpowered | NTC part, fan on H1 | 12-20 |
| FP.10 buzzer at 100 MHz | `tone` 500 / 1000 / 2700 / 4000 / 8000 Hz: ARR 49999 / 24999 / 9258 / 6249 / 3124 = 500.0 / 1000.0 / 2700.1 / 4000.0 / 8000.0 Hz, duty 49.3 % [V] | | 12-20 |
| FP.18a loader, first page write | Loader at 0 (polled, interrupts off), firmware moved to 0x2000, record 0x1F00. Boot check (CRC unit by DMA) matched the pack tool's CRC32 22D4A18C at the first try [V]. First update: START (record erase) OK, the first 256 B page never finished: INFO showed word 64 written, STATR 0x01 (BSY), CTLR 0x00010000 (FTPG). Moved the loader to RAM: same. Cause: PG_STRT set straight after the 64th word while WR_BSY was still 1 (WCH's driver waits WR_BSY after every word, the last too); fixed. Each hang later stalled the core and locked the debugger out ("waiting for busy to go low"); recovered by erasing flash through the RST pin (wch_erase_rst.ps1, chip 0x05) and flashing again, now `tools/panel_rescue.sh` | | 12-20 |
| FP.18b loader, updates over the console | `python -u tools/panel_update.py COM7`: console `update` to READY, 33,368 B in 8.0 s at 115200 (128 B frames, each page written and read back), END CRC32 match, record written, BOOT, firmware BOOT PASS 5.3 ms. Image A (built 18:15:26) to B (18:28:18) and back, both booted [V]. BOOT answer was cut by the reset (stale UART TC flag): TC cleared at each send, fixed [V] | | 12-20 |
| FP.18c loader, cut update + reset | `--stop-after 16384`, then a debugger reset: first silent. Two causes: DMA clock only switched on by the boot check, which a missing record skips; and the debugger's reset leaves its own PLL running, so the clocks are now put back to HSI first, as SystemInit does. After both: "LOADER 1: no valid firmware, link 1 Mbaud", READY sent; the update then finished and the firmware booted [V] | | 12-20 |
| FP.18d loader, wrong CRC, link trigger, idle exit | START with CRC32 +1: all data taken, END answered CRC (loader 22D4A18C, the true value), no record, BOOT refused (STATE) [V]. `link inject A5 01 08 36 AF` (UPDATE): reset into the loader, flags valid + HSE + request [V]. Idle exit: first build repeated its message every pass and never reset; fixed: firmware started 30.0 s after the last frame, BOOT PASS [V]. Not tested: the 1 Mbaud link path (no adapter on CN1), PWR_HOLD held through the loader (instrument off) | H417 sender | 12-20 |
| FP.18e loader, link UART check (owner: is it the H417 UART) | Link = panel USART1 PA9 TX / PA10 RX, no remap, to H417 USART2 PA2/PA3 (PANEL_LINK.md, netlist-verified); both 1 Mbaud 8N1. Loader registers in update mode: USART1 BRR 100 at PCLK2 100 MHz, CTLR1 0x200C, CTLR3 DMAT+DMAR, DMA ch5 RX circular 256 B, ch4 TX; same BRR, pins and channels as the firmware [V]. Two faults fixed: the loader drove PA9 at once (firmware holds it low until the H417 is heard): now low until a good link frame, back to low after 3 s silence; H417 HELLO/PING would have held off the idle exit: only loader frames (0x41-0x45) count now. Full console update on the new loader: 8.0 s, CRC 858798B6, BOOT PASS [V]. Not on real wire: no H417 on CN1. Bench trap: an OpenOCD attach puts its own clock (PLL on HSI, HSE off) into RCC, so the console garbles after a register read until a reset; RCC values read that way are not the firmware's | H417 sender: its PanelLink buffers take 32 B frames, DATA needs up to 133 | 12-20 |
| FP.9b LEDs with 24 V in (owner) | Input 23.64 V (good), power off. Buzzer sounds on `+5V` (owner heard it), so `+5V` is up. No LED lit (owner). Measured in firmware: every LED frame ended after **1 us instead of 722 us**, POWER LED DMA ch6 sent 1 of 26 bytes. Cause: `startFrame` set ch2 TCIE before clearing its flags; ch2 runs the key scan circular, so its TC flag was always set and the interrupt ended the frame at once. Fix: flags cleared before the channels are set up (also in `scanMode`). After: frame 722 us, ch6 0 of 26 left [V]; `keys` now prints both. Pattern run: all red, green, blue, white 2 s each with the POWER LED, walk 0-23, mixed colours, POWER LED green pulsing. Owner: all lit [V]. NTC with `+5V` up reads full scale (open), tach noise 7 edges (was 296): the 73 k of FP.12/13 was the op-amp unpowered; no NTC on H2 [I] | **PASS** | 12-20 |
| FP.9c LED themes (owner: settable, pulsing effects, themes; default PowerAnalyzer orange) | Themes on every key LED not set on its own (H417 per-LED states still win). Effects: solid, breathe, wave, rainbow, comet, twinkle, drift. Themes: brand (default, solid FF6B00 = display kAccent), glow (orange breathe), off, lab, pulse, ocean, rainbow, scanner, ember, aurora, sunset, ice. Console `theme [name]`, `fx <effect> [A] [B] [ms]`. Rendered in the scan interrupt at 30 fps: 121 us solid, 165 us drift [V]; 0 scans dropped, frames 722 us [V]. All 12 shown 5 s each on the board, ended on brand. Key LEDs stay dark until the H417 reports good (`led dark 0` for tests) | owner picks; H417 THEME frame (link v2) | 12-20 |
| FP.9d brand orange looked yellow (owner) | FF6B00 sent raw: green 107/255 drives the LED at 42 %, so it reads yellow. Fix: gamma 2.6 table on every colour channel (green 107 -> 27, B0 -> 97), all colours now in screen space. Flashed, BOOT PASS, render 116 us; keys and POWER LED set to brand orange. Owner: good colour, too bright: default brightness 64 -> 32 (orange keeps its red/green ratio at 32), flashed, BOOT PASS | **PASS** colour (owner) | 12-21 |
| FP.15b link v2 (panel side) | Console inject, panel on the programmer's 3.3 V only (LEDs and buzzer unpowered, read back by console). HELLO answer `A5 05 81 02 00 01 00 C9 1B` (ver 2, fw 0.1). THEME id 5 -> ocean, id 0 -> brand; custom (breathe 00FF00, 2000 ms) ignored at first: the check wanted 11 payload bytes, the frame has 10; fixed, then applied. LED_BRIGHT 16 -> brightness 16. BUZZER 80 -> volume 80. SOUND tone 2000 Hz 200 ms played (528 periods); jingle 5 started. FAN 40 -> fixed, FAN FF -> auto. PING -> PONG then STATUS `A5 0B 86 A0 09 37 00 00 00 00 74 FF 00 ..`: in 2464 mV, out 55 mV, fan 0 rpm 0 %, NTC -14.0 C, flags 0, same as `sense`/`fan`. Refused as meant: custom period 100 ms, theme id 20, tone 20 Hz. BOOT PASS 6.3 ms | **PASS** by inject; real H417 open | 12-21 |
| FP.15c link v2 with 24 V in (owner) | Input 23.64 V. Sequence by inject with a PING every 1 s: brand, ocean, rainbow, rainbow at 64, custom green breathe 2 s, brand; tone 2000 Hz 300 ms at volume 255, then at 48; jingle 5. Keys lit throughout, 0 CRC errors. A first run with 4-6 s gaps and no PING went dark after 3 s: the link rule, not a fault. Owner (run twice): all good; jingle 5 is not the one | **PASS** LEDs and sound (owner); jingle still to pick | 12-21 |

Rule from FP.2: with both LinkEs on the PC, WCH OpenOCD's `wlink_set_index` order is unknown (index 0 was the H417). Panel work needs the H417 LinkE unplugged, or a proven index.
