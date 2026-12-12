# Arduino-Compatible UART / I2C / SPI Libraries

This project includes three PlatformIO libraries under `lib/` that
reimplement Arduino's `HardwareSerial`, `TwoWire` (`Wire`), and `SPIClass`
(`SPI`) APIs directly on top of the CH32H417's `ch32h417_usart`/`_i2c`/`_spi`
SPL drivers. The goal: pre-made Arduino libraries for sensors, displays,
EEPROMs, etc. that call `.begin()`, `.print()`, `.write()`,
`.beginTransmission()`, `.transfer()` and so on should compile and run
against these classes unmodified, the same way they would on a real Arduino
board - while still running on this project's bare-metal `noneos-sdk`
framework (not PlatformIO's separate `arduino` framework).

Everything here was derived from `ref/EXAM/USART/USART_Interrupt`,
`ref/EXAM/I2C/I2C_EEPROM`, `ref/EXAM/SPI/2Lines_FullDuplex`, the vendor's
own `USART_Printf_Init()` in `framework-wch-noneos-sdk/Debug/ch32h417/debug.c`,
and the `ch32h417_usart.h`/`_i2c.h`/`_spi.h`/`_gpio.h`/`_rcc.h` headers -
cited inline in the library source comments wherever a specific fact (GPIO
mode, bus assignment, register behavior) came from one of those.

## Why there's no built-in `Serial`/`Wire`/`SPI` global (and how to add one)

A real Arduino board has one fixed UART/I2C/SPI wired to fixed pins, so the
core can declare `Serial`/`Wire`/`SPI` for you. This chip has 8 USARTs, 4
I2Cs, and 4 SPIs, each usable on multiple different pins - there's no single
"the" instance to predeclare, and no vendor pin-map for this board (see
`DUAL_CORE.md`'s note about `EVT/PUB/SCHPCB/` being Altium files, not a
usable variant table). **You declare the instance(s) you need**, e.g. in
your own `main_v5f_master.cpp`:

```cpp
#include <HardwareSerial.h>
#include <Wire.h>
#include <SPI.h>

HardwareSerial Serial(USART2, {GPIOD, GPIO_Pin_5, GPIO_AF7},   // TX = PD5
                               {GPIOD, GPIO_Pin_6, GPIO_AF7}); // RX = PD6
TwoWire Wire(I2C2, {GPIOC, GPIO_Pin_1, GPIO_AF9},               // SDA = PC1
                    {GPIOC, GPIO_Pin_0, GPIO_AF9});             // SCL = PC0
SPIClass SPI(SPI2, {GPIOB, GPIO_Pin_13, GPIO_AF5},              // SCK  = PB13
                    {GPIOC, GPIO_Pin_1, GPIO_AF5},               // MOSI = PC1 (different port/pin than I2C's PC1 above - pick real, non-conflicting pins for your board)
                    {GPIOC, GPIO_Pin_2, GPIO_AF5});              // MISO = PC2
```

**Naming tip:** `Serial`, `Wire`, and `SPI` (with no trailing number) are
free - the SDK does not define macros with those exact names, only
`USART1`..`USART8`, `I2C1`..`I2C4`, `SPI1`..`SPI4` (peripheral base-address
macros in `ch32h417.h`). Naming your instance `Serial`/`Wire`/`SPI` gets you
the widest compatibility with pre-made libraries that reach for those exact
global names instead of taking a reference parameter. **Do not** name an
instance `USART1`, `SPI2`, `I2C3`, etc. - those symbols are already
`#define`d to `((USARTx_TypeDef *) ...)` pointers, and redeclaring them as
your own variable produces exactly the confusing "expected ')' before '*'
token" compile error this ran into during testing (see git history of this
file's development, or just try it).

## Finding the AF number for your pins

`PeripheralPin{port, pin, af}` requires an explicit alternate-function
number. There is **no automatic pin->AF lookup table** in this library -
`datasheets/CH32H417DS0.md`'s AF assignment is per-pin (each of the 128
pins lists its own AF0-AF15 functions individually, not a small shared
table), so hand-transcribing all of it into a lookup table risked a silent
wrong-AF bug that would be hard to debug. Instead:

1. Open `datasheets/CH32H417DS0.md`.
2. Search for the peripheral signal you want, e.g. `USART1_TX`, `I2C2_SCL`,
   `SPI3_MOSI`.
3. Each hit shows something like `I2S2_CK(AF5)/USART1_TX(AF7)/...` next to
   a specific pin name (e.g. `PA9`) - that pin and AF number is what you
   pass in.

A few pins already confirmed while building/testing this library (safe
starting points, not the only options):

| Signal | Pin | AF | Source |
|---|---|---|---|
| USART1_TX | PA9 | `GPIO_AF7` | `debug.c`'s `USART_Printf_Init()` |
| USART8_TX | PB4 | `GPIO_AF11` | `debug.c`'s `USART_Printf_Init()` |
| USART2_TX / USART2_RX | PD5 / PD6 | `GPIO_AF7` | `ref/EXAM/USART/USART_Interrupt` |
| USART3_TX / USART3_RX | PB10 / PB11 | `GPIO_AF7` | `ref/EXAM/USART/USART_Interrupt` |
| I2C2_SCL / I2C2_SDA | PC0 / PC1 | `GPIO_AF9` | `ref/EXAM/I2C/I2C_EEPROM` |
| SPI2_SCK | PB13 | `GPIO_AF5` | `ref/EXAM/SPI/2Lines_FullDuplex` |
| SPI2_MOSI / SPI2_MISO | PC1 / PC2 | `GPIO_AF5` | `ref/EXAM/SPI/2Lines_FullDuplex` |

## HardwareSerial (UART)

```cpp
Serial.begin(115200);                 // defaults to SERIAL_8N1
Serial.begin(9600, SERIAL_8E1);       // 8 data bits, even parity, 1 stop bit
Serial.print("temp: ");
Serial.print(23.5, 1);                // 1 decimal place
Serial.println();
if (Serial.available() > 0) {
    int c = Serial.read();
}
```

- RX is interrupt-driven into a 64-byte ring buffer (`SERIAL_RX_BUFFER_SIZE`,
  override with a build flag before including the header if you need more),
  so `available()`/`read()` never block - matches a real Arduino Serial.
- TX is a blocking busy-wait on `USART_FLAG_TXE`, matching Arduino's own
  behavior once its TX buffer fills.
- Supported `begin()` configs: `SERIAL_5N1` through `SERIAL_9N1` (all
  data-bit/parity/stop-bit combinations Arduino names; see
  `HardwareSerial.h`).
- Any of `USART1`-`USART8` works; each gets its own dedicated
  `USARTn_IRQHandler`, so you can run multiple `HardwareSerial` instances on
  different USARTs simultaneously.

## Wire (I2C) - master mode only

```cpp
Wire.begin();
Wire.setClock(400000); // default is 100000 (100kHz) if you don't call this

Wire.beginTransmission(0x76);
Wire.write(0xD0);           // e.g. a BME280 "who am I" register address
Wire.endTransmission(false); // false = repeated START, keep the bus for the read below

Wire.requestFrom(0x76, 1);
if (Wire.available()) {
    uint8_t chipId = Wire.read();
}
```

- **Master mode only.** `Wire.begin(address)` (slave mode) and
  `onReceive()`/`onRequest()` are **not implemented** - see the comment
  block at the top of `lib/Wire/src/Wire.h` for why (it needs a full
  interrupt-driven I2C slave event state machine, real additional scope
  beyond "talk to a sensor/EEPROM/RTC chip as a master", the overwhelming
  majority of what a pre-made library needs). Calling `begin(address)` is a
  compile error, not a silent no-op, so you'll find out immediately if a
  library needs it.
- `endTransmission()` returns Arduino's standard codes: `0` success, `1`
  data too long, `2` address NACK, `3` data NACK, `4` other error.
- Unlike the vendor's own `ref/EXAM/I2C/I2C_EEPROM` example (which uses bare
  `while (!I2C_CheckEvent(...));` and hangs forever if a device doesn't
  respond), every wait here is iteration-bounded and returns an error
  instead - a missing/non-ACKing I2C device won't freeze your core.

## SPI - master mode

```cpp
SPI.begin();
SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
digitalCsLow();  // this library does not drive chip-select for you - see below
uint8_t reply = SPI.transfer(0x9F);
digitalCsHigh();
SPI.endTransaction();
```

- **You manage chip-select yourself**, exactly like real Arduino cores do -
  `ref/EXAM/SPI/2Lines_FullDuplex`'s own master-mode example configures
  `SPI_NSS_Soft` for the same reason. Use `GPIO_WriteBit()` around your
  `transfer()` calls (this project has no `digitalWrite()`/`pinMode()`
  shim - those are outside UART/I2C/SPI scope; use the SPL `GPIO_Init()`/
  `GPIO_WriteBit()` directly, or write a small wrapper if you want that
  exact Arduino call spelled out).
- `SPISettings(clockHz, bitOrder, dataMode)` picks the nearest
  `SPI_BaudRatePrescaler` that does not exceed `clockHz`, computed from the
  live bus clock via `RCC_GetClocksFreq()` - not a fixed table, so it
  adapts if you change the system clock configuration.
- Legacy pre-1.0 Arduino calls (`setBitOrder()`, `setDataMode()`,
  `setClockDivider()`) are supported for libraries that still call them
  directly instead of using `SPISettings`/`beginTransaction()`.
- `transfer(void*, size_t)` does an in-place bulk transfer, matching newer
  Arduino cores' bulk-transfer overload.

## Known limitations (by design, not bugs)

- **No Arduino `String` class.** `Print`/`Stream` implement every overload
  that takes a C string, char, or number; `print(String)` and
  `print(Printable&)` don't exist here. A pre-made library that constructs
  and prints `String` objects needs that type provided separately.
- **No `Stream::find()`/`findUntil()`/`readString()`/`parseFloat()`.**
  `readBytes()`, `readBytesUntil()`, and `parseInt()` are implemented and
  cover the common "read a line/number off the wire" cases.
- **Timeouts are polled, not measured against a real clock.** This SDK has
  no free-running `millis()` (`Delay_Ms()`/`Delay_Us()` are one-shot SysTick
  waits that reset on every call - see `Stream.cpp`'s comment for why
  reusing SysTick for a running counter risked colliding with those). Sizes
  are approximate but the default 1000ms timeout is more than adequate for
  line-oriented protocols.
- **I2C is master mode only; SPI has no interrupt/DMA-driven transfer
  mode** (every `transfer()` blocks until done, exactly like the simplest
  Arduino cores) - both are real scope boundaries, not oversights, see the
  header comments in `Wire.h`/`SPI.h`.

## Multi-core note

Every peripheral these libraries touch (GPIO, USART, I2C, SPI) lives on the
single shared system bus both V3F and V5F can reach - see `DUAL_CORE.md`
section 3.1. Declare a given `HardwareSerial`/`TwoWire`/`SPIClass` instance
on **one core only**; if you genuinely need the same physical peripheral
driven from both cores, you must add your own HSEM-guarded critical section
around it (`g_mailbox`'s `HSEM_ID1` pattern in `main_v3f_slave.cpp`/
`main_v5f_master.cpp` is a worked example) - these libraries do not do that
for you.

## Verifying the libraries compile

The three libraries (plus their shared `ArduinoCompat` base) were build- and
link-tested against both the V3F and V5F environments with a throwaway
`main()` exercising every public method (`begin`/`print`/`println`/
`available`/`read`/`peek`/`flush`/Stream timeouts for `HardwareSerial`;
`begin`/`setClock`/`beginTransmission`/`write`/`endTransmission`/
`requestFrom`/`available`/`read` for `Wire`; `SPISettings`/
`beginTransaction`/`transfer`/`transfer16`/bulk `transfer`/`endTransaction`/
legacy setters for `SPI`), then removed once confirmed - it isn't part of
this repo. If you change the library internals, a similar throwaway
`build_src_filter`/environment in `platformio.ini` is the fastest way to
re-check compilation without disturbing `main_v3f_slave.cpp`/
`main_v5f_master.cpp`.
