# Logic port: what the firmware must add

Owner, 12-22: "I need the logic decoder. I also need a way to send logic data out of the unit as well as logic bits in and
out. A logic section where I can also send data, for SPI, I2C and UART, and set it up correctly."

Status, 12-28: **in the firmware from 0.1.57 on** (`board/DigIo`, `board/DigMath.h`, `net/ScpiDig`). Levels, outputs, pulses, SPI and UART
sending and every command run on the board with nothing wired to it. [V] Receiving from a real target on UART, SPI and I2C is not
tried yet: it needs 3.3 to 5.5 V on VCC_EXT and wires. [HW]
Limits from 0.1.61 on: UART 3100 baud to 12.5 Mbaud, SPI 781.25 kHz to 50 MHz, I2C 10 kHz to 1 MHz, 264 bytes a transfer.
I2C over 400 kHz is more than the chip manual promises. [HW] UART over about 1 Mbaud: bytes received at once fit up to 1 KB, more can be lost and is counted.
SPI over 25 MHz goes in 16-bit steps: with single bytes up to 22 of 1000 transfers failed at 40 and 50 MHz during voltage steps, now 0 of 4000. [V]
A target that holds SDA is freed by nine clocks, 50 us each, sent by TIM5 and the DMA: by itself before a transfer after 25 ms, or by `DIG:I2C:FREE`. A held SCL answers `Bus held low`. [HW]
Labels: [V] read in the source, datasheet or manual named. [I] worked out, not checked. [HW] needs the bench.

## 1. What exists

- `src/board/Logic.cpp`: translator on or off, all eight pins as inputs, `read()` gives one snapshot. Console `logic on|off`. [V]
- The sample stream carries no logic data. [V, `Usb.h`, `pa-proto`]
- No bus driver uses these pins. SPI4, I2C2 and USART6 appear nowhere in `src/`. [V, search 12-22]

## 2. Pins

| Line | Pin | Bus signal | Block | AF |
|---|---|---|---|---|
| D0 | PE11 | SPI CS | SPI4_NSS | 5 |
| D1 | PE12 | SPI SCK | SPI4_SCK | 5 |
| D2 | PE13 | SPI MISO | SPI4_MISO | 5 |
| D3 | PE14 | SPI MOSI | SPI4_MOSI | 5 |
| D4 | PC1 | I2C SDA | I2C2_SDA | 9 |
| D5 | PB10 | I2C SCL | I2C2_SCL | 4 |
| D6 | PA0 | UART TX, unit to target | USART6_TX | 8 |
| D7 | PA1 | UART RX, target to unit | USART6_RX | 8 |

[V, `board_pins.h` and the alternate function tables of `DATA/CH32H417DS0.md`]

SPI, I2C and UART use separate pins. The two free DMA channels are the limit: one bus at a time.

## 3. Hardware limits

- `VCC_EXT` (H2.10) must have 3.3 to 5.5 V from the target. Below 3.3 V is not allowed (`notes/smu-logic-port.md` section 3). No 1.8 V or 2.5 V targets.
- The unit cannot measure `VCC_EXT` as far as found. [I] So it cannot tell a missing supply from a low line. The app says to connect it.
- The threshold is fixed by the translator. There is no threshold command, so the app's Threshold field goes away.
- No series resistors on the port. Two drivers against each other have only the parts' own resistance between them. Every pin is an input at start, after a fault, after `*RST` and when the port is off.
- I2C pull-ups are inside the translator. Drive SDA and SCL open drain.

## 4. Resources

### 4a. What runs on DMA now

| Channel | Moves | Type |
|---|---|---|
| DMA1 ch1, ch2 | Debug UART (USART7) send, receive | shared controller |
| DMA1 ch3, ch4 | SPI2 single transfers | shared controller |
| DMA1 ch5, ch6 | I2C4 send, receive (ADS1115, EEPROM) | shared controller |
| DMA1 ch7, ch8 | Acquisition: words to the ADC, samples to the ring | shared controller |
| DMA2 ch1 | Display (V3F) | shared controller |
| DMA2 ch2, ch3 | Front panel UART send, receive | shared controller |
| DMA2 ch4 | Trigger port times | shared controller |
| DMA2 ch5, ch6 | Current sample to the range trip, window of 4 | shared controller |
| **DMA2 ch7, ch8** | **free** | |
| USB 3.0, Ethernet, USB-PD, SD card | Their own data | own DMA inside the block, uses none of the 16 |

[V, source search 12-22.] `MEMORY_MAP.md` line 98 still lists ch6 as free: `CFG_DMA2_WINDOW_CH` uses it.

### 4b. What does not run on DMA now

| Item | How | Fine as it is |
|---|---|---|
| Voltage ramp | TIM2 interrupt every 100 us, one step | Yes |
| Range pins, relays, enables, logic port on or off | One register write | Yes, single levels |
| I2C4 start, address, stop | Interrupt, bytes by DMA | Yes |
| Ethernet PHY status (MDIO) | Checked in the main loop every 20 ms | Yes |
| Packing samples into stream frames, Ethernet copies | CPU, main loop | Yes, but it is the load to watch |

### 4c. What the logic port adds

| Item | DMA | How |
|---|---|---|
| Read levels, set outputs, set direction | No | One register read or write |
| Pulse | No | Timer in hardware, no waiting |
| UART send, receive | **Yes**, ch7, ch8 | Receive runs in a circle, nothing is missed between reads |
| SPI write and read | **Yes**, ch7, ch8 | CS set before, released at the end of the transfer |
| I2C bytes | **Yes**, ch7, ch8 | Start, address, stop and errors by interrupt, as `board/I2c4.cpp` |
| Sampling the pins | **Yes**, ch7, for I2C also ch8 | TIM8 asks for each sample |
| Packing the samples into frames | No | CPU, when the frame is built |
| Sending to the PC | Own DMA of USB or Ethernet | As today |

Requests: SPI4 TX 69, RX 70. I2C2 TX 75, RX 76. USART6 TX 95, RX 96. TIM8 update 36. [V, RM table 10-2] TIM8 is not used in `src/`. [V, search]

Rules: DMA and hardware blocks only, no bit-banging, no waits, no interrupt per byte.

### 4d. Memory now

Main core (V5F). Percentages from RESULTS, build 12-22 04:00. Limit 92 %.

| Region | Used | Left to the limit |
|---|---|---|
| Flash part of the main core, 256 KB | 80.7 % | about 29 KB |
| ITCM, fast code, 128 KB | 78.9 % | about 17 KB |
| DTCM, fast data, 255 KB | 87.7 % | about 11 KB |
| **Flash with no owner, 0x60000 to 0xEFFFF** | **0** | **576 KB** [V, MEMORY_MAP] |

**Flash is not the real limit. Fast memory is.** The logic driver itself is cold code in flash, plus small interrupt handlers in ITCM.

## 4e. Making room

Flash, in this order:

1. **Give the main core more flash.** Move the end of its part from 0x60000 upward. No code gets smaller or slower. Change together: `FLASH` in `ldscripts/CH32H417_v5f_shared.ld`, `BOOT_APP_END` in `include/boot_map.h`, the region in `tools/size_budget.py`, `MEMORY_MAP.md`. The loader is built with it, so run `tools/loader_test.sh`.
   First read DBMODE on the board: 960 KB or 480 KB of flash. [HW] Up to 0x78000 is safe in both cases: 96 KB more, 352 KB in all.
2. **Console commands for the bench behind a build flag**, as `PA_TEST_SCREENS` already is. The biggest in flash are console commands: `cmdPanel` 2.4 KB, `cmdCal` 2.3 KB, `cmdAcq` 1.9 KB, `cmdDmm` 0.8 KB, `cmdPd` 0.8 KB, `cmdStep` 0.8 KB. [V, `nm` on the 12-22 05:42 build] Calibration must stay.
3. **Long help texts to the SD card**, short ones stay.
4. Compile the cold code for size (`-Os`), hot code as it is. Gain not measured.

Fast code (ITCM):

5. `WebUpdate::task` 4.1 KB and `connTask` 3.7 KB are the two biggest. Keep the short check that runs every pass, move the work behind it to flash. They run every pass, so the rule against `PA_COLD` in `task()` applies to the whole function: split it first.

Fast data (DTCM), needed for the sample rings:

| Buffer | Size | Idea | Risk |
|---|---|---|---|
| `s_acqLog` | 8 KB | Move to shared SRAM, it only holds console snapshots | Low [I] |
| `s_tx` (debug UART) | 8 KB | Move to shared SRAM or cut to 2 KB | Low, long prints may be cut [I] |
| `s_acqTx` | 32 KB | One ADC word for every frame of the ring. The scan repeats every 2 frames, so a short ring could do | High: the reader takes the channel from it, and it is in the measurement path. Own task, own bench run [I] |

Moving the first two gives 16 KB. Shared SRAM is full on the web server's side (`V5FNET`, 40 of 40 KB), so its border with the display core's data moves too: that side had 39 KB free. [V, MEMORY_MAP, 12-21]

With 11 + 16 KB, the 20 ms rings fit for UART and SPI (16 KB each, one at a time). I2C reads two ports, so 32 KB for 20 ms: use 10 ms, or read faster than the ring turns. **Measure after steps 1 and the two moves before choosing.**

## 5. Modes

`ch7` and `ch8` are shared, so the port is in one mode at a time.

| Mode | Use | ch7 | ch8 |
|---|---|---|---|
| OFF | Pins are plain inputs or outputs, set and read by command | - | - |
| SPI | Unit is the master | SPI4 TX | SPI4 RX |
| I2C | Unit is the master | I2C2 TX | I2C2 RX |
| UART | Send and receive | USART6 TX | USART6 RX, circular |
| Listen SPI | Sample D0 to D3 for the decoder | port E | - |
| Listen I2C | Sample D4 and D5 | port C | port B |
| Listen UART | Sample D6 and D7 | port A | - |

In the first four modes the levels come from the CPU snapshot, 20 times a second.

## 6. Commands

SCPI, all in the `DIGital` group. Bytes are hex without spaces. At most 264 bytes in one command (the line limit is 576 characters). Wrong values answer -222, a wrong mode -221.

| Command | Meaning |
|---|---|
| `DIG:ENAB ON\|OFF`, `DIG:ENAB?` | Translator on or off |
| `DIG:LEV?` | Levels as a number 0 to 255, D0 is bit 0 |
| `DIG:DIR <mask>`, `DIG:DIR?` | 1 = output. Refused for pins the mode uses |
| `DIG:OUTP <mask>,<value>`, `DIG:OUTP?` | Set output pins in the mask. Set the level before the direction, so a pin never starts at the wrong level |
| `DIG:PULS <line>,<us>` | Invert one output for 1 to 1000000 us, timed by hardware [I: which timer channel reaches each pin is open] |
| `DIG:MODE OFF\|SPI\|I2C\|UART`, `DIG:MODE?` | Bus the unit drives. Turns listening off |
| `DIG:SPI:CONF <Hz>,<0-3>,<MSB\|LSB>,<LOW\|HIGH\|NONE>`, `?` | Clock, mode, bit order, CS. `?` gives the clock really set |
| `DIG:SPI:TRAN? <hex>` | Write and read at the same time. Answers the bytes read |
| `DIG:I2C:CONF <Hz>`, `?` | 10 kHz to 1 MHz |
| `DIG:I2C:FREE`, `DIG:I2C:FREE?` | Nine clocks for a stuck bus. `?`: how often the unit did it by itself |
| `DIG:I2C:SCAN?` | Addresses that answered, comma list, or `NONE` |
| `DIG:I2C:WRIT <addr>,<hex>` | Write |
| `DIG:I2C:READ? <addr>,<n>` | Read n bytes |
| `DIG:I2C:WRRD? <addr>,<n>,<hex>` | Write, repeated start, read n bytes |
| `DIG:UART:CONF <baud>,<7\|8>,<N\|E\|O>,<1\|2>`, `?` | `?` gives the baud really set |
| `DIG:UART:WRIT <hex>` | Send |
| `DIG:TIME?` | `<run>,<transfers since the start>`, then four samples for each of the last 16, the newest first: start, and for I2C first byte written, repeated start, first byte read. The app draws its own transfers with it |
| `DIG:UART:TREA?` | As `READ?`, 192 bytes at most, with times: `<lost>,<errors>,<run>,<pieces>`, for each piece its bytes and the sample at which it was in, then the hex. A main-loop pass late at most |
| `DIG:UART:READ?` | `<lost bytes>,<framing and parity errors>,<hex>`, everything since the last read, 256 bytes at most |
| `DIG:LIST OFF\|SPI\|I2C\|UART`, `?` | Sample these pins into the stream |

Errors the app shows as they are: `-365,"No answer from 0x3C"` (I2C no acknowledge), `-365,"Bus held low"`, `-365,"Port is off"`, `-365,"Timed out"`.

I2C needs a time limit in hardware or in the task loop, and must free a stuck bus. No waiting loop.

`SYST:CAP?` has four names, so the app greys only what is missing: `DIGIO` (levels), `DIGOUT` (direction, output, pulse), `DIGBUS` (SPI, I2C, UART), `DIGLIST` (samples in the stream).

## 7. Logic samples in the stream

One byte for each current and voltage pair: 400 kSPS, D0 is bit 0, same clock as the samples. Pins outside the listened bus read 0, and `mask` says which are real.

The header stays 64 bytes. Changed 12-22: bytes 49 to 51 and 60 to 63 went to the current correction, so the mask is in
the flags and there is no offset field.

| Byte | Field | Now |
|---|---|---|
| 27, the high byte of `flags` | `logicMask`, 0 = no logic | 0 |

- The logic block follows the sample flags at once: it starts at `flagsOff + count`. `frameBytes` counts it. Length: `count / 2` bytes.
- Off: the frame is the same as today, byte for byte. Old PC tools keep working.
- On: the stream grows from 2.4 to about 2.8 MB/s. [I] Check it over Ethernet and USB. [HW]
- Same frame on USB, port 5026 and `/ws/stream`.

How to sample: TIM8 at 400 kHz, started with the acquisition timer, its update request drives ch7. Each port is read as 16 bits. For I2C a second request, one TIM8 channel, drives ch8. The reader packs the bits when it builds a frame.

Memory: 2 bytes for each sample and port, so 0.8 KB for each ms and port. The acquisition ring holds 20 ms and the sender may lag up to 12.8 ms, so the logic ring must cover that lag or be packed into bytes more often. Sizes and where the room comes from: section 4e.

Risk: a display DMA once made the acquisition lose bytes (F27-run-log 27.16). Run the acquisition error counters with listening on. [HW]

## 8. What 400 kSPS can decode

A decoder needs about 4 samples for each bit. [I]

| Bus | Decodes | Does not |
|---|---|---|
| UART | up to 57600, 115200 has 3.5 samples a bit | above 115200 |
| I2C | 100 kHz | 400 kHz |
| SPI | up to about 100 kHz | faster |

Two ways past this, for later:
1. **UART:** USART6 RX decodes any baud rate in hardware. UART mode already gives these bytes, one direction.
2. **Burst:** sample one port at several MHz into a buffer from a trigger, send it afterwards. 8 KB at 5 MHz is 0.8 ms for one port.

Transfers the unit sends itself are known in full at any speed. The app shows them without the decoder.

## 9. Order

1. More flash for the main core (4e step 1). Read DBMODE first.
2. `DIG:LEV?`, `DIG:DIR`, `DIG:OUTP`. Needs no DMA.
3. UART, then I2C, then SPI.
4. Move `s_acqLog` and the debug UART buffer, then listening and the stream block.
5. `DIG:PULS`, burst.

## 10. Bench checks [HW]

- Port on with 3.3 V on `VCC_EXT`: each line in and out, both levels, meter. All inputs after `*RST`, a fault and a restart.
- UART: D6 wired to D7, 256 bytes at 9600, 115200 and 921600, 0 errors.
- I2C: a known sensor, scan, read its ID. Wrong address gives the no answer error. SDA held low gives the held low error, and the unit keeps running.
- SPI: D3 wired to D2, 264 bytes back the same in all four modes, at 25 and 50 MHz. Clock on the scope.
- Listening: 100 kHz I2C and 9600 baud decode right against a logic analyser. Acquisition drops stay 0.
- Low range noise with the port on, off and sending. The target is no change.
