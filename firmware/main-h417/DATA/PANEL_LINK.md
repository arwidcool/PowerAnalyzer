# Panel link: H417 to front-panel V203 (protocol v2)

Spec for the V203 firmware. H417 side: `src/board/PanelLink.*`. Status: v1 written 12-14, v2 and the update relay
written 12-21 (sections 9 and 10), builds clean, not flashed, never run on a real wire.
`[V]` verified, `[I]` inferred, `[HW]` needs the boards.

## 1. Wires

| Net | H417 | V203 | Note |
|---|---|---|---|
| `TX_TO_DISPLAY` | PA2, USART2_TX AF7 | USART1_RX PA10 (`RX_FROM_BOARD`) | [V NL] |
| `RX_FROM_DISPLAY` | PA3, USART2_RX AF7 | USART1_TX PA9 (`TX_TO_BOARD`) | [V NL] |
| `INT_CH` | PC3 | PA15 | not used in v1 (reserved: panel pulls it when an event waits) |

1 000 000 baud, 8N1, no flow control. The V203 keeps TX low (100 k pull-down) and `INT_CH` high-Z until the first
H417 HELLO arrives (power spec, rev 5.4). The H417 receiver sees that as a break: ignored.

## 2. Frame

```
0xA5 | len | type | payload (len-1 bytes) | crc_lo | crc_hi
```

- `len` = 1 + payload bytes, 1 to 32. Update DATA frames from the H417 are longer: up to 133. `0xA5` may appear inside a frame: only the CRC proves a frame.
- CRC16 CCITT (poly 0x1021, init 0xFFFF, MSB first, no final xor) over `len`, `type` and the payload. Little endian.
- Resync: on a bad length or CRC drop one byte and hunt the next `0xA5`. A frame that stops half way for 20 ms is dropped.
- Multi-byte values are little endian. No acknowledgements: loss is covered by state replay (section 5).

## 3. H417 to panel

| Type | Name | Payload | Meaning |
|---|---|---|---|
| 0x01 | HELLO | ver, flags | Sent every 500 ms until the panel answers. `ver` = 2 |
| 0x02 | LED | start, n, n x state | LED states from index `start`. The H417 sends all 25 (start 0, n 25) |
| 0x03 | BACKLIGHT | percent 0..100 | `PWM_BACKLIGHT` duty. Linear in percent |
| 0x04 | RTC_SET | epoch u32 | Unix seconds UTC. Panel sets its RTC, no reply needed (H417 follows with RTC_GET) |
| 0x05 | RTC_GET | (none) | Panel answers RTC |
| 0x06 | STATE | s | 1 instrument good (POWER LED green), 2 going down, 3 fault |
| 0x07 | PING | (none) | Every 1 s while up. Panel answers PONG |
| 0x0E | RESUME | op | Section 11. 0 forget, 1 our Hard Reset comes, 2 the charger's came. Sent before everything else |

LED state byte: high nibble mode, low nibble colour. Mode: 0 off, 1 steady, 2 blink slow (1 Hz), 3 blink fast (4 Hz),
4 pulse (breathing). Colour: 0 white, 1 red, 2 green, 3 blue, 4 yellow, 5 cyan, 6 magenta, 7 orange, 8-15 reserved.
LED index 0..23 = the key LED chain in chain order, 24 = POWER LED (the panel may ignore it: it owns that LED from
its power state and STATE).

## 4. Panel to H417

| Type | Name | Payload | Meaning |
|---|---|---|---|
| 0x81 | HELLO | ver, fw_major, fw_minor, flags | Answer to the H417 HELLO, and again after every panel reset. flags bit 0 = RTC valid (battery held) |
| 0x82 | KEY | id, kind | A key event. kind 1 down, 2 up, 3 long press, 4 auto-repeat |
| 0x83 | ENC | delta i8 | Encoder detents since the last frame, signed, one per detent (12-27; panel 0.2.1 and before: after acceleration). Positive = clockwise. Send at most every 5 ms. The display counts a fast turn as more, for numbers and long lists only |
| 0x84 | POWER | kind | POWER key, sent when it goes down: 1 switched on, 4 wants to switch off: the H417 switches its output off, saves and answers STATE 2 (2, 3: panels up to 0.2). The V203 does the on/off itself; this is for the UI |
| 0x85 | RTC | valid, epoch u32 | Answer to RTC_GET. valid 0 = clock never set (epoch ignored) |
| 0x87 | PONG | uptime_ms u32 | Answer to PING |
| 0x8E | RESUME | answer | 0 forgotten, 1 armed, 2 too soon, 3 clock not running, 4 off |

Key ids: SOFT1..SOFT5 = 0..4 (bottom row), SIDE1..SIDE3 = 5..7 (right side), ENC push = 8 (acts when let go; kind 3 = back; repeats up to 1.5 s = output off), OUTPUT = 9, `.` = 10,
DEL = 11, ENTER = 12, digit d = 16 + d. The matrix debounce, long press (default 600 ms) and repeat are the V203's.
The H417 accepts events only from a panel that sent HELLO since the last link loss.

## 5. Link rules

1. After power-up the H417 sends HELLO every 500 ms. The panel answers HELLO: link up.
2. On every panel HELLO the H417 sends LED (if set), BACKLIGHT (if set), STATE (1 = good), RTC_GET, then THEME,
   LED_BRIGHT, FAN and BUZZER (if a volume was set) from the EEPROM. A panel that resets is brought back to the same
   state by its own new HELLO.
3. The H417 sets its time base from the RTC answer (boot sync). The PC sets it later with RTC_SET.
4. While up the H417 sends PING every 1 s. Any valid frame counts as life. No frame for 3 s: link down, fault
   `panel` (code 50), HELLO again. The panel does the same for the H417 (no frame for 3 s: LEDs and backlight dark, keep the RTC).
   While its link is down the panel answers any good frame, not only HELLO, with its own HELLO first (12-22): after a
   panel reset alone the link is back at the next PING. It also sends HELLO when it is switched on with the link up.
   BACKLIGHT is ignored while the panel is off. When STATE good arrives and no BACKLIGHT came, the panel sets 60 %.
5. Wall-clock time is only for the display. Acquisition time stamps never come from it.

## 6. Mailbox to the UI (V3F)

`g_mailbox.keys` (`include/shared_mailbox.hpp`, layout version "PA57"): `link` (0 down, 1 HELLO sent, 2 up, 3 updating) and a ring
of 8 events, `wr` counts up. Event u16: kind 15:13, id 12:8, value 7:0. Kinds: 1 down, 2 up, 3 long, 4 repeat,
5 encoder (value = signed detents), 6 power (value = POWER kind). V3F keeps its own read count and takes
`(uint8_t)(wr - rd)` events per tick; more than 8 means lost events.

## 7. Console (H417)

`panel` link, counters, last event, settings, status, update. `panel led <0-24> <mode> <colour>`, `panel bl <0-100>`,
`panel rtc`, `panel rtc set <unix s>`, `panel theme <0-11>`, `panel theme custom <fx> <rrggbb> <rrggbb> <ms>`,
`panel bright <0-255>`, `panel vol <0-255>`, `panel fan <0-100|auto>`, `panel sound tone <Hz> <ms>`,
`panel sound jingle <n>`, `panel update`.

`ui`: what the panel screens show now. `ui key <0-25>`, `ui turn <-20 to 20>` and `ui hold` (a long push of the knob,
12-27) press a key or turn the knob without the panel, on the same path as the real ones (12-22). `ui key 8` is the push.

## 8. Test without the panel

Jumper PA2 to PA3. The H417 then receives its own HELLO frames (type 0x01, unknown to it, counted in `rx`): `panel`
shows `rx` rising, `bad 0`, link `hello sent`.
The H417's own HELLO is `A5 03 01 01 00 1D 1B`, a panel's `A5 05 81 01 01 00 01 35 94`.


## 9. Protocol v2 (12-21)

Frames: `reports/PANEL-H417-BRIEF.md` section 3. THEME 0x09 (id, or 0xFF + fx + two colours + period: 10 bytes), LED_BRIGHT 0x0A (a pressed key 0 to 255; from main 0.2.1 and
panel 0.3.1 a second byte: the keys at rest 0 to 255. Without it they glow at 5 %),
BUZZER 0x0B, SOUND 0x0C, FAN 0x0D to the panel; STATUS 0x86 from it after every PONG.

- Settings record: EEPROM 0x900 and 0x940, 16 B + 16 B header, own magic "PST1" (`CFG_PSET_*`). The user settings
  record is not touched. Read after the boot loads of Cal and Settings. Blank: brand, 32, fan auto, the panel's own volume.
- A change goes to the panel at once and to the EEPROM when the store is free. SOUND is never saved.
- STATUS is kept in `PanelLink::status()`, on the console (`panel`), in SCPI `SYST:PAN?` and in `g_mailbox.panel` for
  the display. `SYST:PAN?` answers link, in mV, out mV, fan rpm, fan %, NTC in 0.1 C (32767 = none), flags
  (1 input good, 2 fan stalled, 4 NTC open, 128 a STATUS came since the link came up).
- Not written: the display's settings page (mockups first) and the path from it to V5F.

## 10. Panel update relay (12-21)

`panel update` on the console. `PANEL.BIN` in the SD card root is the panel build's `panel_app.bin`.

1. V5F asks V3F for the file (`Mbox::kReqFile`). V3F reads it whole into the clip player's RAM, pads it to 4 bytes
   with 0xFF and gives address and length in `disp.file_*` (`src/v3f/SdFile`). No clip or SD test while it is held.
2. V5F takes the CRC32 (`include/panel_crc.h`, 64 words a pass). Until here the link runs as usual and the panel is
   not touched: no card, no file or a file over 56 KB ends the update with a line, no fault.
3. UPDATE (0x08). Answer 0x88, then INFO after READY or 500 ms. No answer to UPDATE three times: INFO anyway (a panel
   already in its loader). Link down at the start: INFO at once.
4. START, DATA 128 B at a time, END, BOOT. One frame out, its answer (type | 0x80) within 1 s, 3 tries; END 5 s, 1 try.
   SEQ: on from the loader's offset. BUSY: INFO, its job state printed, then failed.
5. HELLO from the new firmware within 5 s: done, both versions and the total time printed.

While steps 3 to 5 run: no HELLO, no PING, link state 3 (updating), fault 50 never raised. A failure in them raises
fault 55 `panel_update` (arg = step << 8 | status, 0xFF = no answer) and stays until an update goes through. The
panel then waits in its loader: run `panel update` again.

Open: `PANEL.BIN` has no check of its own. A file damaged on the card is sent with a CRC32 that matches it.

Check and fall back, main 0.1.103, panel 0.2.18, panel loader 5 (owner 12-30: exactly as the main board). `net/FwUpdate jobPanel`:

1. `PANEL.BIN`, the firmware that runs, is copied to `PANELOLD.BIN`; the new one becomes `PANEL.BIN` and goes to the panel as above.
2. The panel's loader starts it on trial: BKP DATAR3 = `BOOT_TRIAL_NEW` and the starts so far, under the watchdog.
3. It has to say HELLO within 8 s and keep the link for 10 s. The H417 says STATE 4 all that time, then STATE 1: the panel notes it as good.
4. After three starts without STATE 1, or 4 s without a word from the H417, the panel is in its loader again. READY tells the H417, and
   `PANELOLD.BIN` goes back in. "New firmware did not start. The old one is back."
5. Power cut: `FWPANEL.FLG` has the step, the next start goes on with it. No panel answers: nothing was changed, no fault.

## 11. On again after a USB-C Hard Reset (12-26)

On USB power a PD Hard Reset takes VBUS away from both boards for about 1 s. The rule: `front-panel-v203/include/resume_rule.h`.

1. RESUME 1 or 2: the panel writes the RTC second to BKP DATAR4 to DATAR7 and answers armed. Only then does the H417 send its own
   Hard Reset. No answer after 3 tries of 50 ms, or another answer: no Hard Reset, the instrument stays on, on 5 V.
2. At a POWER-ON reset with a mark at most 4 s old the panel switches on by itself once the input is there. Any other cut: off.
   The mark goes at every start, at switch-off, and after 4 s without a cut.
3. BKP DATAR8 to DATAR10 hold the second and the count of such starts. Our own reset within 60 s of the last one: too soon. The
   charger's own: 3 in a row.

A new type, not a new STATE value: the H417 needs an answer. An older panel ignores it and does not answer, so nothing is reset.
An older H417 never sends it.
