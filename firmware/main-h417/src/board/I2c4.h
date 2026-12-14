/*
 * board/I2c4.h - the I2C bus on SCL (PD12) / SDA (PD13), I2C4 AF4, master, 400 kHz, DMA both ways.
 *
 * On the bus: the ADS1115 (0x48) and the BL24C32 EEPROM (0x50), 2.2 k pull-ups to +3.3V.
 * One transfer at a time, never waited on: start() returns false while the bus is busy (the caller tries again
 * on its next task() pass). The event interrupt sends the address, DMA1 moves the data bytes, the event
 * interrupt (BTF) ends a write, the RX DMA complete ends a read. A transfer still open after
 * CFG_I2C_TIMEOUT_MS is reset by task(). done() runs in interrupt context, or in task() after a timeout.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace I2c4 {

/** ok = every byte ACKed. rx holds nr bytes when ok. */
typedef void (*DoneFn)(bool ok, const uint8_t *rx, uint8_t nr, void *ctx);

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);
void           task();   /* timeout, console probe */

/** Write nw bytes, then (repeated start) read nr bytes. nw, nr <= CFG_I2C_MAX_BYTES; nr is 0 or >= 2.
 *  nw = nr = 0 is an address probe. true = started, false = busy or bad arguments. */
bool start(uint8_t addr, const uint8_t *tx, uint8_t nw, uint8_t nr, DoneFn done, void *ctx);
bool busy();

uint32_t transfers();
uint32_t errors();

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace I2c4
