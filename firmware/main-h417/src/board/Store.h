/*
 * board/Store.h - one record kept in the EEPROM twice (copy 0 and copy 1), each with a CRC32 and a sequence number.
 *
 * Image: magic u32, version u16, length u16, sequence u32, CRC32 u32 (over the first 12 header bytes and the
 * payload), payload. load() reads both copies and takes the valid one with the higher sequence. save() writes the
 * copy that is NOT the newest, reads it back and checks it, so power lost in a save leaves the old copy whole.
 * A save after a load without an answer reads both numbers first, and fails when it still gets none.
 * Never waits: task() moves one step per pass and calls done() from task().
 */
#pragma once

#include <stdint.h>

namespace Store {

enum Result : uint8_t { None, Ok, Part, Blank, Bad, Fail };   /* Part: one copy bad, the other used. Fail: EEPROM I/O */

struct Rec {
    uint16_t addr[2];
    uint32_t magic;
    uint16_t ver;
    uint16_t len;    /* payload bytes, at most CFG_STORE_BUF - 16 */
    uint8_t *data;   /* the RAM copy: load() overwrites it only with a valid payload */
    uint32_t seq;    /* sequence of the copy in use, 0 = none */
    uint8_t  next;   /* the copy the next save() writes */
    Result   res;    /* result of the last load() or save() */
};

typedef void (*DoneFn)(Rec &r);

bool load(Rec &r, DoneFn done, uint32_t under = 0xFFFFFFFFu);   /* false = busy. Only a copy with a number under this one */
bool save(Rec &r, DoneFn done);
bool busy();
void task();

uint32_t crc32(const uint8_t *p, uint32_t n, uint32_t before = 0u);   /* before: of the bytes in front of them */

}  // namespace Store
