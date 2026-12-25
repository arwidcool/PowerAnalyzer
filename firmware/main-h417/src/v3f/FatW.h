#pragma once
/*
 * v3f/FatW.h - FAT32 files for the web app on the SD card: read, create, append, remove, move between the root and
 * one level of folders, make and drop a folder. PORTABLE: no hardware, host test test/fatw_test.cpp on image files.
 *
 * Never waits. One operation at a time: start it, then call want() / done() like v3f/Fat32: want() names one block
 * transfer (read or write), the caller does it (SDMMC DMA on the board) and calls done(). result() is Busy until the
 * operation ends. Every operation ends with its changes on the card (no write-back left over), so the read-only
 * Fat32 module, the clip player and the panel file see the card as it is.
 *
 * Power loss: writes are ordered so a cut at any block leaves either the old or the new state of every directory
 * entry, never an entry pointing into free clusters. At worst clusters are left allocated and unused (a leak that
 * a PC's disk check frees). Order per operation in FatW.cpp. A single 512 B block write is taken as atomic.
 *
 * 8.3 names, 11 bytes space-padded, upper case ("APP     JS "). dir: nullptr = the root, else a folder in the root.
 * Long-name entries are skipped; a deleted short entry leaves its long-name parts orphaned (ignored by every OS).
 */
#include <stdint.h>

namespace FatW {

constexpr uint16_t kCache  = 4u;    /* sector cache slots */
constexpr uint32_t kWork   = (kCache + 1u) * 512u;   /* work memory: the cache and one zero block */
constexpr uint16_t kMaxNew = 128u;   /* clusters one append may add: 64 KB with 512 B clusters */

enum class Res : uint8_t { Busy, Ok, NotFound, NoVolume, Full, IoError, Bad };

struct Io {
    bool     write;
    uint32_t lba;
    uint16_t n;      /* 512 B blocks */
    uint8_t *buf;    /* 16-byte aligned */
};

/** work: kWork bytes, 16-byte aligned. maxBlocks: blocks per transfer at most. Forgets any mounted volume. */
void init(uint8_t *work, uint16_t maxBlocks);
void unmount();   /* the card went away or was changed */

/* Operations. false = one is running (nothing started). */
bool stat(const char *dir, const char *name);                                   /* size() */
bool read(const char *dir, const char *name, uint32_t off, uint8_t *buf, uint32_t max);  /* off: multiple of 512 */
bool create(const char *dir, const char *name);   /* empty file, an old one is truncated; append() writes to it */
bool append(const uint8_t *buf, uint32_t n);      /* the created file; only the last append may be under a block multiple */
bool remove(const char *dir, const char *name);
bool move(const char *dir, const char *name, const char *toDir);   /* replaces toDir/name; NotFound = not in dir */
bool mkdir(const char *name);     /* in the root; Ok when it exists */
bool rmdir(const char *name);     /* everything in it, then the folder; NotFound when there is none */
bool list(uint32_t from, uint8_t *buf, uint32_t max);   /* files of the root, from the from-th on: 32 B entries, got() bytes */


bool     want(Io &io);
void     done(bool ok);
Res      result();
uint32_t size();      /* stat, read: the file's size */
uint8_t  dirMiss();   /* the last create() found no folder: 1 = a second look from the card found it (bad read), 2 = it is not on the card */
uint32_t got();       /* read: bytes put in buf (whole blocks read, the tail of the last one is not file data) */

}  // namespace FatW
