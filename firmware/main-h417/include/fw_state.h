/*
 * fw_state.h - the update state in flash at BOOT_STATE_ADDR: one 8 KB sector of 256 B pages. Written by the firmware
 * (net/FwUpdate), read and added to by the loader (src/loader/Swap.h).
 *
 *   page 0      Head. Written last, so half a staging never counts.
 *   page 1, 2   check of every sector: BOOT_STAGE_SECTORS of the new firmware, then of the old one. The check is the CRC32
 *               plus the sum of the words, never the CRC32 alone: the image record ends with its own CRC, so the CRC32 of its
 *               sector is the same for every record there is, and a new V5F image alone would leave the old record in
 *   page 13..31 pictures of the loader's screen (src/loader/pics.bin)
 *   page 3..12  log: one entry a page, only added, never changed. All 64 words of an entry are the same: a page cut
 *               short is no entry and is skipped
 *
 * Sector k of a firmware: k < v3Sectors from BOOT_REC_ADDR on (record and V3F image), the others from BOOT_V5F_ADDR.
 */
#pragma once

#include <stdint.h>

#include "boot_map.h"

namespace FwState {

constexpr uint32_t kMagic = 0x31534150u;   /* "PAS1" */
constexpr uint32_t kBlank = 0xE339E339u;   /* RM 46.5.4 note */
constexpr uint32_t kPageWords = BOOT_PAGE_BYTES / 4u;
constexpr uint32_t kTableWords = 2u * kPageWords;
constexpr uint32_t kLogFirst = 3u, kLogEnd = 13u;
constexpr uint32_t kPicsAt = kLogEnd * BOOT_PAGE_BYTES, kPicsBytes = BOOT_SECTOR - kPicsAt, kPicsMagic = 0x31434950u;   /* "PIC1" */

struct Head {
    uint32_t magic;
    uint32_t v3Sectors, v5Sectors;
    uint32_t newRec, oldRec;      /* last word of each firmware's image record */
    uint32_t tableCrc;            /* of kTableWords */
    char     newVer[40], oldVer[40];
    uint32_t spare[37];
    uint32_t crc;                 /* of the 63 words before it */
};
static_assert(sizeof(Head) == BOOT_PAGE_BYTES, "one page");
static_assert(2u * BOOT_STAGE_SECTORS <= kTableWords, "table");
static_assert(BOOT_STAGE_ADDR + BOOT_STAGE_SECTORS * BOOT_SECTOR == BOOT_LDR2_ADDR, "map");

constexpr uint32_t kLog = 0x474F4C00u;   /* "\0LOG" | Entry */
enum Entry : uint8_t {
    kDone = 1,        /* the new firmware is in, checked */
    kTry,             /* started, not confirmed yet */
    kGood,            /* the firmware runs well: it stays */
    kBackNoStart,     /* going back: three starts and never good */
    kBackAsked,       /* ... the user asked */
    kBackFlash,       /* ... the flash did not take it */
    kBackDamaged,     /* ... the staging area does not match its table */
    kBackDone,        /* the old firmware is in again */
    kDrop,            /* void: another firmware was written over it */
    kSeen,            /* how it ended was shown */
    kEntries
};
constexpr uint32_t kTries = 3u;

/** The log in one word: bit e = entry e is there; tries in bits 24 up. free: first blank page, 0 = none. */
struct Log {
    uint32_t bits, tries, free;
    bool has(Entry e) const { return (bits >> e & 1u) != 0u; }
    bool back() const { return (bits & (1u << kBackNoStart | 1u << kBackAsked | 1u << kBackFlash | 1u << kBackDamaged)) != 0u; }
};

inline Log readLog(const volatile uint32_t *sector)
{
    Log l{0u, 0u, 0u};
    for (uint32_t p = kLogFirst; p < kLogEnd; p++) {
        const volatile uint32_t *w    = sector + p * kPageWords;
        const uint32_t           v    = w[0];
        bool                     same = true;
        for (uint32_t i = 1u; i < kPageWords && same; i++) {
            same = w[i] == v;
        }
        if (!same) {
            continue;
        }
        if (v == kBlank) {
            l.free = l.free != 0u ? l.free : p;
        } else if ((v & ~0xFFu) == kLog && (v & 0xFFu) < kEntries) {
            l.bits |= 1u << (v & 0xFFu);
            l.tries += (v & 0xFFu) == kTry ? 1u : 0u;
        }
    }
    return l;
}

inline uint32_t sectorAddr(uint32_t v3Sectors, uint32_t k)
{
    return k < v3Sectors ? BOOT_REC_ADDR + k * BOOT_SECTOR : BOOT_V5F_ADDR + (k - v3Sectors) * BOOT_SECTOR;
}

}  // namespace FwState
