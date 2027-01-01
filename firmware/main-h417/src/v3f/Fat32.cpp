// v3f/Fat32.cpp - one root file from a FAT32 volume (Microsoft FAT specification 1.03: BPB, FAT32 entries, 8.3
// directory entries). PORTABLE.
#include "Fat32.h"

#include <string.h>

#include "pa_cold.h"

namespace Fat32 {

namespace {

enum class Step : uint8_t { Idle, Mbr, Vbr, Dir, DirFat, File, FileFat, Map, End };

constexpr uint16_t kSec      = 512u;
constexpr uint32_t kEoc      = 0x0FFFFFF8u;   // end of chain and above
constexpr uint32_t kClusMask = 0x0FFFFFFFu;

Step        s_step = Step::Idle;
Status      s_status = Status::Idle;
bool        s_issued;
const char *s_name;
uint8_t    *s_dst, *s_sec;
uint32_t    s_max;
uint16_t    s_maxBlocks;
uint32_t    s_vol, s_fat, s_data, s_spc, s_clusters, s_volSectors;
uint32_t    s_clus, s_secIdx;   // the cluster being read and the sector in it
uint32_t    s_size, s_off;
uint16_t    s_runN;
Extent     *s_ext;                 // locate(): the list, its size and the pieces in it
uint32_t    s_extMax, s_extN, s_clusLeft;

uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

void finish(Status st)
{
    s_status = st;
    s_step   = Step::End;
}

bool sig(const uint8_t *s) { return s[510] == 0x55u && s[511] == 0xAAu; }

PA_COLD bool parseVbr(const uint8_t *s, uint32_t vol)
{
    Volume v;
    if (!volume(s, vol, v)) {
        return false;
    }
    s_vol        = vol;
    s_fat        = v.fat;
    s_data       = v.data;
    s_spc        = v.spc;
    s_volSectors = v.sectors;
    s_clusters   = v.clusters;
    s_clus       = v.root;
    s_secIdx     = 0u;
    return true;
}

bool clusOk(uint32_t c) { return c >= 2u && c < s_clusters + 2u; }

uint32_t lbaOf(uint32_t clus) { return s_data + (clus - 2u) * s_spc; }

/* next cluster from the FAT sector in s_sec; false = end of chain or a bad entry (status set) */
bool nextClus(Status atEnd)
{
    const uint32_t n = u32(s_sec + (s_clus * 4u) % kSec) & kClusMask;
    if (n >= kEoc) {
        finish(atEnd);
        return false;
    }
    if (!clusOk(n)) {
        finish(Status::NoVolume);
        return false;
    }
    s_clus   = n;
    s_secIdx = 0u;
    return true;
}

/* locate(): cluster c is the next one of the file; false = too many pieces */
bool addClus(uint32_t c)
{
    const uint32_t lba = lbaOf(c);
    if (s_extN != 0u && s_ext[s_extN - 1u].lba + s_ext[s_extN - 1u].n == lba) {
        s_ext[s_extN - 1u].n += s_spc;
    } else if (s_extN == s_extMax) {
        finish(Status::TooBig);
        return false;
    } else {
        s_ext[s_extN++] = {lba, s_spc};
    }
    s_clus = c;
    return true;
}

/* locate(): follows the chain through the FAT sector in s_sec, at most its 128 entries */
void map()
{
    const uint32_t sec = s_clus * 4u / kSec;
    for (uint32_t i = 0; i < kSec / 4u && s_clusLeft != 0u && s_clus * 4u / kSec == sec; i++) {
        const uint32_t n = u32(s_sec + (s_clus * 4u) % kSec) & kClusMask;
        if (!clusOk(n)) {
            finish(Status::NoVolume);   /* the chain ends before the file does */
            return;
        }
        if (!addClus(n)) {
            return;
        }
        s_clusLeft--;
    }
    if (s_clusLeft == 0u) {
        finish(Status::Done);
    }
}

/* one directory sector in s_sec: found -> File, end -> NoFile */
void scanDir()
{
    for (uint16_t i = 0; i < kSec; i += 32u) {
        const uint8_t *e = s_sec + i;
        if (e[0] == 0x00u) {
            finish(Status::NoFile);
            return;
        }
        const uint8_t attr = e[11];
        if (e[0] == 0xE5u || (attr & 0x0Fu) == 0x0Fu || (attr & 0x18u) != 0u || memcmp(e, s_name, 11) != 0) {
            continue;   /* deleted, long-name part, volume label or directory, other name */
        }
        s_size = u32(e + 28);
        const uint32_t first = ((uint32_t)u16(e + 20) << 16) | u16(e + 26);
        if (s_ext == nullptr && ((uint64_t)s_size + kSec - 1u) / kSec * kSec > s_max) {
            finish(Status::TooBig);
            return;
        }
        if (s_size == 0u) {
            finish(Status::Done);
            return;
        }
        if (!clusOk(first)) {
            finish(Status::NoVolume);
            return;
        }
        if (s_ext != nullptr) {
            s_clusLeft = (s_size - 1u) / (s_spc * kSec);   /* after the first */
            if (addClus(first)) {
                s_step = Step::Map;
                if (s_clusLeft == 0u) {
                    finish(Status::Done);
                }
            }
            return;
        }
        s_clus   = first;
        s_secIdx = 0u;
        s_off    = 0u;
        s_step   = Step::File;
        return;
    }
    if (++s_secIdx >= s_spc) {
        s_step = Step::DirFat;
    }
}

}  // namespace

PA_COLD bool volume(const uint8_t *s, uint32_t vol, Volume &v)
{
    if (!sig(s) || (s[0] != 0xEBu && s[0] != 0xE9u) || u16(s + 11) != kSec || memcmp(s + 82, "FAT32   ", 8) != 0) {
        return false;
    }
    const uint32_t spc = s[13], rsvd = u16(s + 14), nf = s[16], fatSz = u32(s + 36), root = u32(s + 44);
    const uint32_t tot = u16(s + 19) != 0u ? u16(s + 19) : u32(s + 32);
    if (spc == 0u || (spc & (spc - 1u)) != 0u || rsvd == 0u || nf == 0u || fatSz == 0u || root < 2u || fatSz > tot / nf ||
        rsvd >= tot - nf * fatSz) {
        return false;
    }
    const uint32_t meta = rsvd + nf * fatSz;
    v = {vol + rsvd, fatSz, nf, vol + meta, spc, (tot - meta) / spc, root, tot, u16(s + 48)};
    return true;
}

bool partition(const uint8_t *s, uint32_t &vol)
{
    for (uint16_t p = 446u; sig(s) && p < 510u; p += 16u) {
        if (s[p + 4] == 0x0Bu || s[p + 4] == 0x0Cu) {   /* FAT32 CHS, FAT32 LBA */
            vol = u32(s + p + 8);
            return true;
        }
    }
    return false;
}

void begin(const char *name83, uint8_t *dst, uint32_t max, uint8_t *sector, uint16_t maxBlocks)
{
    s_name      = name83;
    s_dst       = dst;
    s_max       = max;
    s_sec       = sector;
    s_maxBlocks = maxBlocks == 0u ? 1u : maxBlocks;
    s_size      = 0u;
    s_volSectors = 0u;
    s_issued    = false;
    s_status    = Status::Busy;
    s_step      = Step::Mbr;
    s_ext       = nullptr;
}

void locate(const char *name83, Extent *ext, uint32_t max, uint8_t *sector)
{
    begin(name83, nullptr, 0u, sector, 1u);
    s_ext    = ext;
    s_extMax = max;
    s_extN   = 0u;
}

bool want(Read &r)
{
    if (s_issued) {
        return false;
    }
    switch (s_step) {
    case Step::Mbr:     r = {0u, 1u, s_sec}; break;
    case Step::Vbr:     r = {s_vol, 1u, s_sec}; break;
    case Step::Dir:     r = {lbaOf(s_clus) + s_secIdx, 1u, s_sec}; break;
    case Step::DirFat:
    case Step::Map:
    case Step::FileFat: r = {s_fat + s_clus * 4u / kSec, 1u, s_sec}; break;
    case Step::File: {
        const uint32_t left = (s_size - s_off + kSec - 1u) / kSec;
        uint32_t       n    = s_spc - s_secIdx;
        n = n < left ? n : left;
        n = n < s_maxBlocks ? n : s_maxBlocks;
        s_runN = (uint16_t)n;
        r      = {lbaOf(s_clus) + s_secIdx, s_runN, s_dst + s_off};
        break;
    }
    default:
        return false;
    }
    s_issued = true;
    return true;
}

void done(bool ok)
{
    if (!s_issued) {
        return;
    }
    s_issued = false;
    if (!ok) {
        finish(Status::IoError);
        return;
    }
    switch (s_step) {
    case Step::Mbr:
        if (parseVbr(s_sec, 0u)) {           /* a card formatted without a partition table */
            s_step = Step::Dir;
            return;
        }
        s_step = Step::Vbr;
        if (!partition(s_sec, s_vol)) {
            finish(Status::NoVolume);
        }
        return;
    case Step::Vbr:
        if (!parseVbr(s_sec, s_vol)) {
            finish(Status::NoVolume);
            return;
        }
        s_step = Step::Dir;
        return;
    case Step::Dir:
        scanDir();
        return;
    case Step::DirFat:
        if (nextClus(Status::NoFile)) {
            s_step = Step::Dir;
        }
        return;
    case Step::File:
        s_off += (uint32_t)s_runN * kSec;
        s_secIdx += s_runN;
        if (s_off >= s_size) {
            finish(Status::Done);
        } else if (s_secIdx >= s_spc) {
            s_step = Step::FileFat;
        }
        return;
    case Step::Map:
        map();
        return;
    case Step::FileFat:
        if (nextClus(Status::NoVolume)) {    /* chain ends before the file does: a broken volume */
            s_step = Step::File;
        }
        return;
    default:
        return;
    }
}

Status   status() { return s_status; }
uint32_t size() { return s_status == Status::Done ? s_size : 0u; }
uint32_t volumeStart() { return s_vol; }
uint32_t volumeSectors() { return s_volSectors; }
bool     tail(uint32_t n, Tail &t)
{
    if (s_volSectors == 0u || s_spc == 0u) {
        return false;
    }
    t.clusters = (n + s_spc - 1u) / s_spc;
    if (s_clusters <= 8u * t.clusters) {   /* FatW.cpp parseVbr() leaves this part free on larger volumes only: on a small one files go there */
        return false;
    }
    const uint32_t c = s_clusters + 2u - t.clusters;
    t.lba            = lbaOf(c);
    t.fatLba         = s_fat + c / 128u;
    t.at             = c % 128u;
    return true;
}

}  // namespace Fat32
