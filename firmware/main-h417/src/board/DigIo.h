/*
 * board/DigIo.h - the logic port D0 to D7 as outputs, and as SPI, I2C or UART (app/docs/LOGIC-FIRMWARE-SPEC.md).
 *
 * D0 to D3 SPI4 CS, SCK, MISO, MOSI. D4, D5 I2C2 SDA, SCL. D6, D7 USART6 TX, RX. One bus at a time, not while listening: both use
 * DMA2 ch7 and ch8. The bytes go by DMA, the steps between them once a main-loop pass. No interrupt, no waiting.
 * The connector side works only with 3.3 to 5.5 V on VCC_EXT, which the unit cannot measure.
 */
#pragma once

#include <stdint.h>

namespace DigIo {

enum class Bus : uint8_t { Off, Spi, I2c, Uart };   /* as LogicTap::Bus */

/** code 0: done or started. kWait: not now, ask again. Else the SCPI error and its text. */
struct Res {
    int16_t     code;
    const char *why;
};
constexpr int16_t kWait = 1;

constexpr uint16_t kMaxBytes = 264u;   /* a page of 256, its command and address */
constexpr uint32_t kBaudMin = 3100u, kBaudMax = 12500000u;
constexpr uint32_t kSpiMin = 781250u, kSpiMax = 50000000u;   /* the level shifter ends here */
constexpr uint32_t kI2cMin = 10000u, kI2cMax = 1000000u;   /* over 400 kHz the manual promises nothing */

struct Uart {
    uint32_t baud;      /* set: asked. read: what the divider gives */
    uint8_t  bits;      /* 7, 8 */
    char     parity;    /* N, E, O */
    uint8_t  stop;      /* 1, 2 */
};
struct Spi {
    uint32_t hz;
    uint8_t  mode;      /* 0 to 3 */
    bool     lsb;
    uint8_t  cs;        /* active low, active high, not driven */
};

Res     mode(Bus b);
Bus     mode();
uint8_t used();         /* lines of the bus, one bit each */

Res     dir(uint8_t mask);              /* 1 = output */
uint8_t dir();
void    out(uint8_t mask, uint8_t v);   /* kept for a line that is an input: it starts with that level */
uint8_t out();
Res     pulse(uint8_t line, uint32_t us);

void        uart(const Uart &u);
const Uart &uart();
void        spi(const Spi &s);
const Spi  &spi();
void        i2c(uint32_t hz);
uint32_t    i2c();

enum class Do : uint8_t { Spi, I2c /* write nw, then read nr */, Scan, Free /* clocks for a target that holds SDA */ };
Res  start(const void *who, Do what, uint8_t addr, const uint8_t *tx, uint16_t nw, uint16_t nr);
/** false: it runs. The bytes stay until the next start. Scan: 16 bytes, a bit for each address. */
bool done(const void *who, Res &r, const uint8_t *&rx, uint16_t &n);
void drop(const void *who);             /* its connection is gone */

/* When the last transfers were on the lines, as sample numbers of the acquisition (Acq::place(), run runId()): the app draws them
 * on its graph. A transfer: the start. I2C: START, first byte written, repeated START, first byte read, 0 for none. */
constexpr uint8_t kMarks = 16u, kGot = 32u;
struct Mark {
    uint32_t at[4];
};
uint32_t run();                         /* the acquisition run they are counted in */
uint32_t marks();                       /* transfers since the start of the unit */
Mark     mark(uint32_t n);              /* n back from the newest. The last kMarks are kept */
/** Bytes received by UART, in one piece: how many, and the sample at which the last of them was in, a main-loop pass late at most. */
struct Got {
    uint32_t end, at;
};
uint16_t uartTimed(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad, Got (&g)[kGot], uint8_t &n);

uint32_t freed();                       /* times a target that held SDA was clocked free before a transfer */

Res      uartSend(const uint8_t *d, uint16_t n);
uint16_t uartTake(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad);

void giveCh8();         /* USB-C power needs DMA2 ch8: SPI and UART off */
void off();             /* every line an input again */
extern bool g_active;   /* task() has work */
void task();

}  // namespace DigIo
