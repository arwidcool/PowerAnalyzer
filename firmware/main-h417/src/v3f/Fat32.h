#pragma once
/*
 * v3f/Fat32.h - finds one file in the root of a FAT32 volume and reads it whole, or says where it lies. Read only. PORTABLE: no hardware,
 * so the host test (test/fat32_test.cpp) runs it on a disk image.
 *
 * Never waits. The caller owns the block device: want() says which blocks to read where, the caller reads them
 * (DMA on the board) and calls done(). Volume: a FAT32 partition in the MBR, or a whole-card FAT32 volume. 512-byte
 * sectors. 8.3 names only (FONTS.BIN).
 */
#include <stdint.h>

namespace Fat32 {

enum class Status : uint8_t { Idle, Busy, Done, NoVolume, NoFile, TooBig, IoError };

struct Extent {
    uint32_t lba, n;   // 512-byte blocks in one piece on the card
};

struct Read {
    uint32_t lba;
    uint16_t n;     // 512-byte blocks
    uint8_t *dst;
};

struct Volume {
    uint32_t fat, fatSz, nf;       // first FAT, its blocks, how many
    uint32_t data, spc, clusters;  // first data block, blocks per cluster, clusters
    uint32_t root, sectors, info;  // root folder's cluster, whole volume, FSInfo block in it
};
/** What the boot block s at block vol says. false = no FAT32 volume. Used by v3f/FatW too. */
bool volume(const uint8_t *s, uint32_t vol, Volume &v);
/** The first FAT32 partition of the partition table s. false = none */
bool partition(const uint8_t *s, uint32_t &vol);

/** name83: 11 bytes, space padded ("FONTS   BIN"). dst: max bytes, a multiple of 512. sector: 512 B work buffer.
 *  Both 16-byte aligned. maxBlocks: blocks per read at most. */
void   begin(const char *name83, uint8_t *dst, uint32_t max, uint8_t *sector, uint16_t maxBlocks);
/** Where a file of any size lies, for a caller that streams it: max pieces at most, more = TooBig. */
void   locate(const char *name83, Extent *ext, uint32_t max, uint8_t *sector);
bool   want(Read &r);      // true: read r, then done()
void   done(bool ok);
Status status();
uint32_t size();           // file bytes, once Done
uint32_t volumeStart();    // its first sector on the card
uint32_t volumeSectors();  // FAT32 volume size, 512 B sectors
struct Tail {
    uint32_t lba;          // the last clusters that hold n sectors
    uint32_t fatLba, at, clusters;   // their FAT entries: from entry `at` of that block on
};
bool     tail(uint32_t n, Tail &t);  // false = no volume, or too small

}  // namespace Fat32
