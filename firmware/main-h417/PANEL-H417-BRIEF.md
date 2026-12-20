# Front panel: H417 work brief (12-21)

For the H417 firmware session. Written by the panel (V203) session. Spec: `DATA/PANEL_LINK.md` (v1).
Panel side: `../front-panel-v203` (`src/board/Link.cpp`, `src/loader`, `include/boot_map.h`, `tools/panel_update.py`).
`[V]` verified, `[I]` inferred, `[HW]` needs the boards.

## 1. Where it stands

| Part | H417 | Panel |
|---|---|---|
| Link v1 (HELLO, LED, BACKLIGHT, RTC, STATE, PING, keys, encoder, POWER) | written 12-14, `src/board/PanelLink.*`, loopback only | on the board, proven by console inject [V] |
| Real wire between the two | never run | never run |
| Panel update relay (UPDATE + loader frames) | written 12-21, builds clean, not flashed (`DATA/PANEL_LINK.md` 10) | loader on the board, 8.0 s for 33 KB over the console [V] |
| Settings (theme, LED brightness, buzzer, fan) from the H417 EEPROM | written 12-21, not flashed; display settings page not written | v2 frames on the board, PASS by console inject 12-21 [V] |
| Panel status (input voltage, fan, NTC) to the H417 | written 12-21: console, `SYST:PAN?`, mailbox; not flashed | STATUS frame on the board, PASS by console inject 12-21 [V] |

The panel side of v2 (section 3) is written. Use the frame numbers below as they are.

## 2. Job 1: real-wire test of v1 (no code)

1. Both boards on, link cable in (`TX_TO_DISPLAY`, `RX_FROM_DISPLAY`, GND).
2. H417 console `panel`: expect `link up`, `bad 0`, `fw 0.1`.
3. Press keys and turn the encoder: `panel` shows the events, the UI gets them.
4. `panel led 3 1 2` lights key LED 3 green. `panel led 3 0 0` gives it back to the theme.
5. `panel bl 50`, `panel rtc`, `panel rtc set <unix s>`.
6. Pull the cable: fault `panel` (50) after 3 s; plug back: up again with the same LEDs.

Record in `docs/bringup/FP-run-log.md` and RESULTS.md.

## 3. Job 2: protocol v2 (code)

HELLO `ver` becomes 2. A v1 panel ignores unknown types, so nothing breaks. Little endian, same framing.

### H417 to panel

| Type | Name | Payload | Meaning |
|---|---|---|---|
| 0x09 | THEME | id u8 | Key LED theme by number, list below |
| 0x09 | THEME (custom) | 0xFF, fx u8, A rgb 3 B, B rgb 3 B, period_ms u16 | Own colours and effect. Period 200-60000 |
| 0x0A | LED_BRIGHT | level u8 | 0-255, default 32 |
| 0x0B | BUZZER | volume u8 | 0-255, 0 = silent |
| 0x0C | SOUND | kind u8, n u16, ms u16 | kind 0 = tone (n = Hz), 1 = jingle (n = number) |
| 0x0D | FAN | mode u8 | 0-100 = fixed %, 0xFF = auto |

Theme ids: 0 brand (default), 1 glow, 2 off, 3 lab, 4 pulse, 5 ocean, 6 rainbow, 7 scanner, 8 ember, 9 aurora,
10 sunset, 11 ice. Effect ids: 0 none, 1 solid, 2 breathe, 3 wave, 4 rainbow, 5 comet, 6 twinkle, 7 drift.
An LED frame with mode 0 (off) shows the theme on that key. Any other mode overrides it.

### Panel to H417

| Type | Name | Payload | Meaning |
|---|---|---|---|
| 0x86 | STATUS | in_mV u16, out_mV u16, fan_rpm u16, fan_pct u8, ntc_dC i16, flags u8 | Sent after every PONG (1 s). ntc_dC 0x7FFF = no sensor. flags: bit 0 input good, bit 1 fan stalled, bit 2 NTC open |

### H417 code for v2

- `PanelLink`: senders for 0x09-0x0D, parser for 0x86, `CFG_PANEL_VER` 2. Constants in `board_config.h`.
- Settings in the EEPROM (S14 store): theme (id or the custom 10 bytes), LED brightness, buzzer volume, fan mode.
  Defaults: brand, 32, current volume, auto.
- Link rule 2 grows: on every panel HELLO also send THEME, LED_BRIGHT, BUZZER, FAN from the EEPROM.
- UI (V3F) settings page: theme, brightness, volume, fan. The values go V3F to V5F through the mailbox, V5F sends
  and saves. Mockups by the ui-mockup skill first.
- Status to the UI and SCPI: panel input voltage, fan rpm, NTC. Console `panel` prints them.
- Console: `panel theme <id>`, `panel bright <n>`, `panel vol <n>`, `panel fan <0-100|auto>`.

## 4. Job 3: panel update relay (code)

The H417 updates the panel over the link with the panel's own loader. The bytes are the same as
`tools/panel_update.py`: read it, it is the reference sender.

1. Image source: `PANEL.BIN` on the SD card root (the panel build's `panel_app.bin`). Console `panel update`.
2. Send UPDATE (0x08). The panel answers 0x88 and resets into the loader. The loader sends READY (0xC0).
3. INFO (0x45) once. Answer byte 2 flags: bit 0 firmware valid, bit 2 HSE up (the link needs it).
4. START (0x41): length u32, CRC32 u32. CRC32 is the CH32 CRC unit's: `loader_pack.crc32_unit` (word wise, poly
   0x04C11DB7, init FFFFFFFF, no reflection, no final xor). Pad the image to 4 bytes with 0xFF.
5. DATA (0x42): offset u32 + 128 B. Answer: status u8, next offset u32. Status 1 (SEQ) = resend from that offset.
6. END (0x43): answer status, then CRC32 u32. Allow 5 s. BOOT (0x44): the panel starts the new firmware.
7. Then the normal HELLO again. Its fw version must be the new one.

Rules for the H417 side:
- A state machine in `PanelLink::task()`: one frame out, wait for its answer (type | 0x80), 1 s per answer, 3 tries.
  Status 5 (BUSY): send INFO and report it. Never a wait loop.
- TX frames up to 137 B (len 133): `CFG_PANEL_PAYLOAD_MAX` 32 is too small. Give the update its own TX size.
  RX answers stay under 32 B.
- During the update: no HELLO or PING, link state "updating" in `panel` and the mailbox, fault 50 not raised.
  A failed or cut update raises its own fault and stays visible. The panel loader keeps the old record until the
  new CRC matches, so a cut update leaves the panel in the loader, never bricked. Re-run the update.
- Print one line per 4 KB. Report the total time (expect about 0.5 s at 1 Mbaud, the console took 8.0 s at 115200).

## 5. Tests

- Before the panel is wired: `panel loop` (PA2 to PA3 jumper), section 8 of `DATA/PANEL_LINK.md`.
- Real wire: job 1 list, then each v2 frame by console, status values against a meter on the input.
- Update: a good update, a cut update (pull the cable mid-way, then update again), a wrong CRC (refused).
- The panel session watches the panel console (debug UART, 115200) on request.

## 6. Rules

- Repo rules in `../../AGENTS.md`: no blocking, DMA, every constant in `board_config.h`, memory map first.
- Flash only with the owner's OK. Commit by pathspec. Never push.
- Never touch the panel's programmer or flash the panel from this session.
- Text: short, concise, direct (concise-text skill).
