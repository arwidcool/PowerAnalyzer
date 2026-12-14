# Panel link: H417 to front-panel V203 (protocol v1)

Spec for the V203 firmware. H417 side: `src/board/PanelLink.*`. Status: written 12-14, not run against a panel.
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

- `len` = 1 + payload bytes, 1 to 32. `0xA5` may appear inside a frame: only the CRC proves a frame.
- CRC16 CCITT (poly 0x1021, init 0xFFFF, MSB first, no final xor) over `len`, `type` and the payload. Little endian.
- Resync: on a bad length or CRC drop one byte and hunt the next `0xA5`. A frame that stops half way for 20 ms is dropped.
- Multi-byte values are little endian. No acknowledgements: loss is covered by state replay (section 5).

## 3. H417 to panel

| Type | Name | Payload | Meaning |
|---|---|---|---|
| 0x01 | HELLO | ver, flags | Sent every 500 ms until the panel answers. `ver` = 1 |
| 0x02 | LED | start, n, n x state | LED states from index `start`. The H417 sends all 25 (start 0, n 25) |
| 0x03 | BACKLIGHT | percent 0..100 | `PWM_BACKLIGHT` duty. Linear in percent |
| 0x04 | RTC_SET | epoch u32 | Unix seconds UTC. Panel sets its RTC, no reply needed (H417 follows with RTC_GET) |
| 0x05 | RTC_GET | (none) | Panel answers RTC |
| 0x06 | STATE | s | 1 instrument good (POWER LED green), 2 going down, 3 fault |
| 0x07 | PING | (none) | Every 1 s while up. Panel answers PONG |

LED state byte: high nibble mode, low nibble colour. Mode: 0 off, 1 steady, 2 blink slow (1 Hz), 3 blink fast (4 Hz),
4 pulse (breathing). Colour: 0 white, 1 red, 2 green, 3 blue, 4 yellow, 5 cyan, 6 magenta, 7 orange, 8-15 reserved.
LED index 0..23 = the key LED chain in chain order, 24 = POWER LED (the panel may ignore it: it owns that LED from
its power state and STATE).

## 4. Panel to H417

| Type | Name | Payload | Meaning |
|---|---|---|---|
| 0x81 | HELLO | ver, fw_major, fw_minor, flags | Answer to the H417 HELLO, and again after every panel reset. flags bit 0 = RTC valid (battery held) |
| 0x82 | KEY | id, kind | A key event. kind 1 down, 2 up, 3 long press, 4 auto-repeat |
| 0x83 | ENC | delta i8 | Encoder detents since the last frame, signed, after acceleration (V203 owns it). Positive = clockwise. Send at most every 5 ms |
| 0x84 | POWER | kind | POWER key: 1 short press, 2 long press, 3 release. The V203 does the on/off itself; this is for the UI |
| 0x85 | RTC | valid, epoch u32 | Answer to RTC_GET. valid 0 = clock never set (epoch ignored) |
| 0x87 | PONG | uptime_ms u32 | Answer to PING |

Key ids: SOFT1..SOFT5 = 0..4 (bottom row), SIDE1..SIDE3 = 5..7 (right side), ENC push = 8, OUTPUT = 9, `.` = 10,
DEL = 11, ENTER = 12, digit d = 16 + d. The matrix debounce, long press (default 600 ms) and repeat are the V203's.
The H417 accepts events only from a panel that sent HELLO since the last link loss.

## 5. Link rules

1. After power-up the H417 sends HELLO every 500 ms. The panel answers HELLO: link up.
2. On every panel HELLO the H417 sends LED (if set), BACKLIGHT (if set), STATE (1 = good), RTC_GET. A panel that
   resets is brought back to the same state by its own new HELLO.
3. The H417 sets its time base from the RTC answer (boot sync). The PC sets it later with RTC_SET.
4. While up the H417 sends PING every 1 s. Any valid frame counts as life. No frame for 3 s: link down, fault
   `panel` (code 50), HELLO again. The panel does the same for the H417 (no PING for 3 s: dim LEDs, keep the RTC).
5. Wall-clock time is only for the display. Acquisition time stamps never come from it.

## 6. Mailbox to the UI (V3F)

`g_mailbox.keys` (`include/shared_mailbox.hpp`, layout version "PA55"): `link` (0 down, 1 HELLO sent, 2 up) and a ring
of 8 events, `wr` counts up. Event u16: kind 15:13, id 12:8, value 7:0. Kinds: 1 down, 2 up, 3 long, 4 repeat,
5 encoder (value = signed detents), 6 power (value = POWER kind). V3F keeps its own read count and takes
`(uint8_t)(wr - rd)` events per tick; more than 8 means lost events.

## 7. Console (H417)

`panel` link, counters, last event. `panel led <0-24> <mode> <colour>`, `panel bl <0-100>`, `panel rtc`,
`panel rtc set <unix s>`.

## 8. Test without the panel

Jumper PA2 to PA3. The H417 then receives its own HELLO frames (type 0x01, unknown to it, counted in `rx`): `panel`
shows `rx` rising, `bad 0`, link `hello sent`. `panel loop` makes the H417 send three frames as if it were the panel:
HELLO (v1, fw 1.0, RTC valid), key 3 down, encoder +2. Expect `link up`, `keys 2`, and `last 5/0/2` (the encoder).
The same bytes by hand: HELLO `A5 05 81 01 01 00 01 35 94`; the H417's own HELLO is `A5 03 01 01 00 1D 1B`.
