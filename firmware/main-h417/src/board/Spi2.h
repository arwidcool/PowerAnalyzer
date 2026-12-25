/*
 * board/Spi2.h - the shared SPI2 bus (PB13 SCK, PB14 MISO, PB15 MOSI, AF5), master, DMA both ways.
 *
 * One transfer at a time, never waited on: start() returns false while the bus is busy (the caller tries
 * again on its next task() pass). The driver drops the device's chip select, DMA1 clocks the bytes, and the
 * RX transfer-complete interrupt (the last bit is in) raises chip select and calls done().
 * Each transfer carries its own mode and clock, so the DAC8551 (mode 1) and the ADC share the bus.
 *
 * S12: the bus can be lent to the acquisition (board/Acq), which then drives SPI2 itself (16-bit frames, its own
 * DMA). While lent, start() parks one transfer (returns true, busy() is true) and calls the lender's onPark().
 * The lender stops its frames at a frame boundary and calls runParked() (ISR-safe), which sends the parked
 * transfer on this driver's DMA; its completion interrupt calls the lender's onDone() after the caller's done().
 * A transfer for the lender's own chip select is refused while lent.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace Spi2 {

struct Device {
    uint8_t  cs;        /* PIN_ chip select, active low, idle high */
    uint8_t  cpol;      /* 0 or 1 */
    uint8_t  cpha;      /* 0 or 1 */
    uint32_t maxHz;     /* SCK at or under this */
};

typedef void (*DoneFn)(const uint8_t *rx, uint8_t n, void *ctx);

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);

/** Queues nothing: true = started, false = bus busy (try again next pass). n <= CFG_SPI2_MAX_BYTES. */
bool start(const Device &dev, const uint8_t *tx, uint8_t n, DoneFn done, void *ctx);
bool busy();
void task();         /* restarts a stalled transfer (overrun or late), raises FAULT_SPI2 */
uint32_t recovered();

/* S12: lend the bus to the acquisition */
typedef void (*Hook)();
bool lend(Hook onPark, uint8_t lenderCs);   /* true = bus idle, now lent */
void unlend();                              /* bus back; a parked transfer starts now */
bool lent();
bool parked();
const uint8_t *toSlot(Hook onDone);   /* the parked write goes through DacSlot: its bytes. nullptr = none. onDone at ch4's end */
void slotBack();                      /* not sent: parked again */
bool inSlot();                        /* a write is in DacSlot, or waits for its period there */
bool claim();                         /* nobody starts a transfer until release(). false = one runs or waits */
void release();
void runParked(Hook onDone);                /* ISR-safe: send the parked transfer, onDone() after it */

uint32_t transfers();
uint32_t errors();
uint32_t sckHz(uint32_t maxHz);   /* the SCK a device with this limit gets */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Spi2
