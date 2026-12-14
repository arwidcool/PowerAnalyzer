# S17 front-panel link and S18 logic port + trigger: report

Written 12-14 overnight. Both cores build, `fw_rules: clean`, `Memory: PASS, both cores`, no warnings.
Not flashed, not run on hardware. `[V]` verified, `[I]` inferred, `[HW]` needs the board.
Protocol for the V203 firmware: `DATA/PANEL_LINK.md`.

## Numbers added (V5F, measured against the build before S17, 6c19183)

| | Before | After | Added |
|---|---|---|---|
| ITCM | 67 664 B (51.6 %) | 74 236 B (56.6 %) | 6 572 B |
| DTCM | 107 568 B | 108 152 B | 584 B |
| V5F image flash | 68 344 B | 74 940 B | 6 596 B |
| Mailbox | 236 B | 254 B of 256 | 18 B |

ITCM is large for what it does: about 5.5 KB of it is console, init and protocol code that is marked `PA_COLD`
(`include/pa_cold.h`, section `.text.cold`). The V5F linker script has no flash section for it, so it still lands in
ITCM. With a `.text.cold` output in FLASH it moves with no source change, leaving the USART2 interrupt (48 B).
Cold-section is open item 2 in `DATA/MEMORY_MAP.md` (needs the I-cache).

## S17 design

- **Wires** [V NL]: `TX_TO_DISPLAY` PA2 = USART2_TX AF7, `RX_FROM_DISPLAY` PA3 = USART2_RX AF7. 1 Mbaud, BRR = 100 MHz / 1 M
  = 100 [I, 0 % error], HCLK clock like USART7.
- **DMA**: DMA1 is full, so DMA2: ch2 TX (request 87), ch3 RX circular 256 B (request 88). DMA2 ch1 stays the display.
  New `system/Dma2_h417.*`.
- **Idle-line interrupt** (USART2_IRQHandler, 48 B): reads STATR then DATAR, counts errors, sets "frame ended". `task()`
  parses from the ring when that flag is set, or after 4 ms of unparsed bytes. A frame that stops half way is dropped after 20 ms.
- **Frame**: `A5 | len | type | payload | crc16`, CRC16 CCITT. Resync by dropping one byte. No byte queue on TX: one
  frame at a time, built from pending flags (LED, backlight, RTC set, RTC get, state, ping).
- **Link**: H417 sends HELLO every 500 ms until the panel answers HELLO (panel waits for it: power spec rev 5.4). Then
  state replay (LED, backlight if set, STATE good, RTC_GET), PING every 1 s, 3 s of silence = down + fault 50 `panel`
  (only if it was up before, so a unit without a panel stays quiet).
- **RTC**: the RTC answer sets `epochNow()` (Unix seconds + millis). `panel rtc set <unix s>` sets the panel RTC, reads it back.
- **Backlight**: percent to the panel (`PWM_BACKLIGHT` is on the V203). The old `lcd bl` still goes to the V3F display
  controller (51h), a different thing.
- **Mailbox** (layout "PA55"): `keys.link` and a ring of 8 u16 events (kind, id, value). Events only from a panel that
  said HELLO. Left 2 bytes of the 256. No V3F consumer written: the UI mapping of keys to screens is not defined yet;
  `Mbox::keyKind/keyId/keyVal` read an event.
- **Console**: `panel` (link, version, counters, last event), `panel led|bl|rtc|rtc set|loop`.
- V203 side: nothing exists under `front-panel/` for the link firmware (only `ch32v20x-main`, the WCH SDK copy, and the specs);
  the spec was read and `DATA/PANEL_LINK.md` is written to it. `INT_CH` (PC3) is unused in v1.
- Fault 50 `panel` (Warn), table in `board_faults.cpp` of its own (42-49 belong to others).

## S18 design

- **Pins** [V NL]: logic port `U25` TXS0108, `OE_LL` PC0 (idle low, 10 k pull-down: port off). Inputs IO0..IO7 on
  PE11, PE12, PE13, PE14, PC1, PB10, PA0, PA1 (all plain MCU pins). `logic [on|off]` prints `IO7..0`.
- **`OE_BUF` (PF12) is not the logic port.** It is the display buffer enable (`U43`, 74LVC16244A nOE pins, netlist
  `OE_BUF ; U19.49 U43.1 U43.24 U43.25 U43.48`). V3F drives it low in `LcdBus::begin`. The S18 text in the task and in
  TEST-PLAN lists it with the logic port; nothing here drives it, `logic` only prints its level.
- **Trigger**: `U23` SN74LVC1T45, A = connector side (`TRIG_IN_OUT` via 220 R), B = `TRIG_MCU`, DIR = `TRIG_DIR` (PC2,
  R93 pull-up). DIR high = A to B = connector to MCU (input) [I, SN74LVC1T45 truth table]. Idle is input. VCCA = VCCB =
  3.3 V, so the trigger has no level translation: the 1.8 / 3.3 / 5 V check applies to the logic port.
- **Timer**: PF7 is TIM10_CH4 (AF9) [V DS]. TIM11_CH2 would also reach PF7 but TIM11 is the charge pump timebase.
  TIM10 is the counter of TIM9 periods (`board/Acq`, read only): a timestamp is an acquisition frame number (1.25 us)
  since `acq start`. Only CH4 registers of TIM10 are written; Acq writes CTLR1, PSC, ATRLR, CNT and SMCFGR.
- **Trigger in** (`trig in [rise|fall]`): CC4 input capture, filter 8 HCLK (rejects under 80 ns), CC4 DMA request,
  DMA2 ch4 circular into 32 words. No interrupt. `task()` counts new entries; overcapture (CC4OF) = fault 51 `trig`.
- **Trigger out** (`trig out [delay us [width us]]`): output compare CH4. Forced low, then toggle mode with the first
  compare value; at the first match the pin goes high and the DMA writes the second value into the compare register;
  at the second match it goes low. Start is at least 8 frames (10 us) ahead, width at least 2 frames. PF7 is driven low
  before TRIG_DIR goes low; back to input and DIR high when done.
- **Needs the acquisition running** (`acq start`): it is the timebase. Both commands refuse otherwise.
- **Logic sampling with the acquisition by DMA: documented, not built.** The 8 pins sit on four ports
  (E: bits 11-14, C: bit 1, B: bit 10, A: bits 0-1). One DMA channel reads one port, so it needs four DMA2 channels
  (ch5-ch8 are free), each reading `GPIOx->INDR` as a halfword on the same timer request into its own ring, and one timer
  to pace them (TIM10 CC channel 1 or 2 as a compare event, at 800 kHz). The reader merges four rings: bit extract per
  sample. Costs 4 x ring RAM (2 B a sample, 16 KB for 8192 samples) and 4 DMA channels sharing the bus with the
  acquisition DMAs; the acquisition SPI2 DMA missed bytes once when a display DMA shared a controller (F27-run-log 27.16),
  so it needs a bench run with the acquisition DMA error counters. Not built: the ring size and the sample rate are the
  owner's call, and it would exceed the "keep ITCM small" rule today.

## Bench procedure (not run)

Output stays off in S17 and S18: `vout 0`, `k1 0` after each step and before any rewiring (24 V in, K1 open).

**S17.** Panel not needed for 17.1-17.3.
1. Jumper PA2 to PA3 (H417 only). `panel`: link `hello sent`, `rx` rising, `bad 0`, `uart 0`. [HW]
2. `panel loop`: `panel up: link v1, fw 1.0` printed, `panel` shows link up, `keys 2`, `last 5/0/2`. [HW]
3. Wait 4 s: link stays up (the echoed PINGs count as life). Remove the jumper: after 3 s `panel link lost`, `faults` shows 50. [HW]
4. With the real panel (V203 firmware written to `PANEL_LINK.md`): `panel` link up, press keys: `last` follows;
   turn the encoder; `panel led 0 1 2` (key LED 0 steady green), `panel bl 50`, `panel rtc`, `panel rtc set <unix>`
   then `panel rtc` shows it. [HW]
5. Scope or logic analyser on PA3 at 1 Mbaud: HELLO frame `A5 03 01 01 00 1D 1B` every 500 ms while down. [HW]

**S18.** Signal generator on a 3.3 V logic level first.
1. `logic`: port off, `IO7..0` any. `logic on`: `OE_LL` PC0 high (meter). Generator 1.8 V, 3.3 V, 5 V square (low 0 V)
   on one IO pin at a time through `H2`, with `VCC_EXT` on `H2.10` at the same voltage: `logic` shows the bit
   follow (reads 1 at 1.8 V needs the translator output above the MCU VIH: [HW]). All eight pins. `logic off`.
2. `acq start`. Generator 3.3 V pulses at 1 kHz on the trigger connector. `trig in rise`: `edges` rises, `frame`
   deltas `+1000 us`. `trig in fall`: same. At 5 V (the 220 R and the clamp D24: [I]) check the same.
3. `trig out 100 20`: pulse on the connector, 20 us wide, scope on the connector (50 ohm load: 0.58 V, 1 Mohm: 3.3 V).
   `pulse done` prints. `trig out` default 10 us. Measure the delay from the `acq` start to the pulse: matches TIM10. [HW]
4. `acq stop` during an armed pulse: `pulse aborted`. `trig off`.
5. `logic off`, `trig off`, `vout 0`, `k1 0`.

## Unverified

- Everything runs only on paper: no flash, no scope. USART2 BRR and the DMA request numbers (87, 88, 48) are from RM Table 10-2.
- DMAMUX numbering for DMA2 (`DMA_MuxChannelConfig` with index 8 + n - 1) is from the RM text and the SDK source [I].
- Whether TIM10 input capture and output compare work while the counter is an external-clock slave (ITR3) [HW].
  If CC4 does nothing, the fallback is a free-running TIM10 on HCLK and TIM9's CNT at capture time.
- The sub-frame position of an edge is not known (1.25 us). Mapping a timestamp to a ring index in `board/Acq`: the
  ring index is the frame counter, TIM10 counts the same periods, but the offset between them (start, DAC pauses) is not
  measured [HW].
- The idle-line interrupt dummy read of DATAR could take a byte that arrives within ns of the idle event: the CRC then
  rejects that frame (counted in `bad`).
- The V203 side is not written, so frames from a real panel are untested.
- TRIG_DIR polarity [I from the truth table]. If a pulse never appears on the connector, swap the level in `Logic.cpp`.
- A parallel agent may also bump `CFG_MBOX_MAGIC` or add mailbox fields: only 2 bytes are left.

STATUS: DONE
