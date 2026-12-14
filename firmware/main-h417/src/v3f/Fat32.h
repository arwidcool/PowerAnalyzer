#pragma once
/*
 * v3f/Fat32.h - finds one file in the root of a FAT32 volume and reads it whole. Read only. PORTABLE: no hardware,
 * so the host test (test/fat32_test.cpp) runs it on a disk image.
 *
 * Never waits. The caller owns the block device: want() says which blocks to read where, the caller reads them
 * (DMA on the board) and calls done(). Volume: a FAT32 partition in the MBR, or a whole-card FAT32 volume. 512-byte
 * sectors. 8.3 names only (FONTS.BIN).
 */
#include <stdint.h>

namespace Fat32 {

enum class Status : uint8_t { Idle, Busy, Done, NoVolume, NoFile, TooBig, IoError };

struct Read {
    uint32_t lba;
    uint16_t n;     // 512-byte blocks
    uint8_t *dst;
};

/** name83: 11 bytes, space padded ("FONTS   BIN"). dst: max bytes, a multiple of 512. sector: 512 B work buffer.
 *  Both 16-byte aligned. maxBlocks: blocks per read at most. */
void   begin(const char *name83, uint8_t *dst, uint32_t max, uint8_t *sector, uint16_t maxBlocks);
bool   want(Read &r);      // true: read r, then done()
void   done(bool ok);
Status status();
uint32_t size();           // file bytes, once Done
uint32_t volumeSectors();  // FAT32 volume size, 512 B sectors

}  // namespace Fat32
