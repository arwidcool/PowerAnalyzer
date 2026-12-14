/*
 * board/Eeprom.h - the BL24C32 (4 KB, 32 B pages, address 0x50) on I2C4, through board/I2c4 (DMA).
 *
 * One operation at a time, never waited on: read() and write() return at once, task() issues one I2C4 transfer
 * per step and calls done() from task() context. A write is split at page boundaries; after each page task()
 * lets the write cycle run (CFG_EEPROM_WRITE_MS), then polls the address until the part ACKs (ACK polling).
 * 'eeprom' (console): ACK probe, 'eeprom test' (S19 pattern write/read on the scratch area).
 */
#pragma once

#include <stdint.h>


namespace Eeprom {

typedef void (*DoneFn)(bool ok, void *ctx);

bool read(uint16_t addr, uint8_t *buf, uint16_t n, DoneFn done, void *ctx);          /* false = busy, bad range */
bool write(uint16_t addr, const uint8_t *data, uint16_t n, DoneFn done, void *ctx);  /* data stays valid until done */
bool probe(DoneFn done, void *ctx);                                                  /* ok = the part ACKs */
bool busy();
void task();

void cmd(uint8_t argc, char **argv);   /* the 'eeprom' command, registered in Cal::cmds */

}  // namespace Eeprom
