// v3f/FatW.cpp - see FatW.h. Microsoft FAT specification 1.03: BPB, FSInfo, FAT32 entries, 8.3 directory entries.
// PORTABLE.
//
// Each operation is written top to bottom as a resumable function (a protothread: PT_* below). A step that needs a
// block it does not have returns, the caller moves the block, and the next call goes on from the same line. State that
// lives over a wait is in file-scope variables; locals never cross a wait.
//
// Write order (power loss), "|" = every changed block written before going on:
//   create   old entry set empty | old chain freed |          new entry |
//   append   new clusters marked end-of-chain and chained to each other | data | last cluster -> first new | entry size |
//   remove   entry deleted | chain freed |
//   move     target entry = source entry (one block: old or new, never half) | source entry deleted | old chain freed |
//            a cut after the first step leaves two entries on one chain: move() again sees that and only deletes the
//            source, so the commit of an update can be run again from any point.
//   mkdir    cluster marked | zeroed, "." and ".." | entry |
//   rmdir    per entry: entry deleted | chain freed;  then the folder's entry deleted | its chain freed |
//   folder full: new cluster marked | zeroed | linked |
#include "FatW.h"

#include "board_config.h"

#include <string.h>

#include "pa_cold.h"

#include "pt.h"

namespace {

using FatW::Res;

// clang-format off
#define PT_OK(pt)       do { if (s_err != Res::Ok) { PT_EXIT(pt); } } while (0)
#define PT_SUB(pt, spt, call) do { (spt).pc = 0; PT_WAIT(pt, (call)); PT_OK(pt); } while (0)
#define PT_NEED(pt, p, lba)   do { PT_WAIT(pt, ((p) = need(lba)) != nullptr || s_err != Res::Ok); PT_OK(pt); } while (0)
#define PT_DATA(pt, wr, lba, n, buf) do { dataIo((wr), (lba), (n), (buf)); PT_WAIT(pt, s_ioSt == IoSt::None); PT_OK(pt); } while (0)
// clang-format on

constexpr uint32_t kEoc = 0x0FFFFFF8u, kEocW = 0x0FFFFFFFu, kClusMask = 0x0FFFFFFFu;

enum class Op : uint8_t { None, Stat, Read, Create, Append, Remove, Move, Mkdir, Rmdir, List };
enum class IoSt : uint8_t { None, Want, Issued };

struct Slot {
    uint32_t lba, seq;
    bool     valid, dirty;
};

uint8_t *s_work, *s_zero;
uint16_t s_maxBlk;
Slot     s_slot[FatW::kCache];
uint32_t s_tick;

IoSt     s_ioSt;
FatW::Io s_io;
int8_t   s_ioSlot;   // -1: file data
uint8_t  s_ioCopy;   // FAT copy being written

Op       s_op;
bool     s_busy;
Res      s_err, s_res, s_opRes;
uint32_t s_size, s_got;

// volume
bool     s_mounted, s_fsDone;
uint32_t s_vol, s_fat, s_fatSz, s_nf, s_data, s_spc, s_spcSh, s_clusters, s_alEnd, s_root, s_fsinfo, s_hint;

// arguments
char           s_dir[11], s_dir2[11], s_name[11];
bool           s_hasDir, s_hasDir2;
uint32_t       s_off, s_max, s_n;
uint8_t       *s_buf;
const uint8_t *s_src;

// open file for append
bool     s_wOpen;
uint32_t s_wLba, s_wOff, s_wFirst, s_wLast, s_wSize;

// read cursor: the cluster of a file at an index, kept for the next sequential read
uint32_t s_rcFirst, s_rcIdx, s_rcClus;

uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
void     p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
void     p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }

bool     clusOk(uint32_t c) { return c >= 2u && c < s_clusters + 2u; }
uint32_t lbaOf(uint32_t c) { return s_data + ((c - 2u) << s_spcSh); }
uint32_t fatLba(uint32_t c) { return s_fat + (c >> 7); }
uint32_t fatGet(const uint8_t *p, uint32_t c) { return u32(p + (c & 127u) * 4u) & kClusMask; }
void     fatSet(uint8_t *p, uint32_t c, uint32_t v) { uint8_t *q = p + (c & 127u) * 4u; p32(q, (u32(q) & ~kClusMask) | (v & kClusMask)); }
uint32_t entClus(const uint8_t *e) { return ((uint32_t)u16(e + 20) << 16) | u16(e + 26); }
void     setClus(uint8_t *e, uint32_t c) { p16(e + 20, c >> 16); p16(e + 26, c & 0xFFFFu); }
bool     isFat(uint32_t lba) { return lba >= s_fat && lba < s_fat + s_fatSz; }
uint8_t *slotBuf(int i) { return s_work + (uint32_t)i * 512u; }

// ---------------------------------------------------------------- block cache

void writeBack(int i)
{
    s_io     = {true, s_slot[i].lba, 1u, slotBuf(i)};
    s_ioSlot = (int8_t)i;
    s_ioCopy = 0u;
    s_ioSt   = IoSt::Want;
}

/* the block, or nullptr: a transfer was asked for (or an error is set); call again after it */
uint8_t *need(uint32_t lba)
{
    for (int i = 0; i < (int)FatW::kCache; i++) {
        if (s_slot[i].valid && s_slot[i].lba == lba) {
            s_slot[i].seq = ++s_tick;
            return slotBuf(i);
        }
    }
    if (s_ioSt != IoSt::None || s_err != Res::Ok) {
        return nullptr;
    }
    int v = 0;
    for (int i = 0; i < (int)FatW::kCache; i++) {
        if (!s_slot[i].valid) {
            v = i;
            break;
        }
        if (s_slot[i].seq < s_slot[v].seq) {
            v = i;
        }
    }
    if (s_slot[v].valid && s_slot[v].dirty) {
        writeBack(v);
        return nullptr;
    }
    s_slot[v] = {lba, 0u, false, false};
    s_io      = {false, lba, 1u, slotBuf(v)};
    s_ioSlot  = (int8_t)v;
    s_ioSt    = IoSt::Want;
    return nullptr;
}

void dirty(uint32_t lba)
{
    for (Slot &s : s_slot) {
        if (s.valid && s.lba == lba) {
            s.dirty = true;
        }
    }
}

void dataIo(bool wr, uint32_t lba, uint32_t n, uint8_t *buf)
{
    if (wr) {   /* a cached copy of a block written around the cache is stale */
        for (Slot &s : s_slot) {
            if (s.valid && s.lba - lba < n) {
                s.valid = false;
            }
        }
    }
    s_io     = {wr, lba, (uint16_t)n, buf};
    s_ioSlot = -1;
    s_ioSt   = IoSt::Want;
}

void dropCache()
{
    for (Slot &s : s_slot) {
        s.valid = false;
    }
}

// ---------------------------------------------------------------- volume

bool sig(const uint8_t *s) { return s[510] == 0x55u && s[511] == 0xAAu; }

PA_COLD bool parseVbr(const uint8_t *s, uint32_t vol)
{
    if (!sig(s) || (s[0] != 0xEBu && s[0] != 0xE9u) || u16(s + 11) != 512u || memcmp(s + 82, "FAT32   ", 8) != 0) {
        return false;
    }
    const uint32_t spc = s[13], rsvd = u16(s + 14), nf = s[16], fatSz = u32(s + 36), root = u32(s + 44);
    const uint32_t tot = u16(s + 19) != 0u ? u16(s + 19) : u32(s + 32);
    if (spc == 0u || spc > 128u || (spc & (spc - 1u)) != 0u || rsvd == 0u || nf == 0u || nf > 4u || fatSz == 0u || root < 2u) {
        return false;
    }
    if (fatSz > tot / nf || rsvd + nf * fatSz >= tot) {
        return false;
    }
    const uint32_t meta = rsvd + nf * fatSz;
    s_vol   = vol;
    s_fat   = vol + rsvd;
    s_fatSz = fatSz;
    s_nf    = nf;
    s_data  = vol + meta;
    s_spc   = spc;
    s_spcSh = 0u;
    while ((1u << s_spcSh) < spc) {
        s_spcSh++;
    }
    s_clusters = (tot - meta) >> s_spcSh;
    if (s_clusters > fatSz * 128u - 2u) {
        s_clusters = fatSz * 128u - 2u;   /* the FAT holds fewer entries than the data area has clusters */
    }
    const uint32_t keep = (CFG_SPILL_SECTORS + spc - 1u) >> s_spcSh;   /* the end is the stream's (v3f/SdSpill); files already there stay */
    s_alEnd  = s_clusters > 8u * keep ? s_clusters - keep : s_clusters;
    s_root   = root;
    s_fsinfo = u16(s + 48) != 0u && u16(s + 48) != 0xFFFFu ? vol + u16(s + 48) : 0u;
    s_hint   = 2u;
    return clusOk(root);
}

Pt s_mPt;
bool mount()
{
    uint8_t *p;
    PT_BEGIN(s_mPt);
    if (s_mounted) {
        PT_EXIT(s_mPt);
    }
    dropCache();
    PT_NEED(s_mPt, p, 0u);
    if (parseVbr(p, 0u)) {   /* a card formatted without a partition table */
        s_mounted = true;
        PT_EXIT(s_mPt);
    }
    s_vol = 0u;
    if (sig(p)) {
        for (uint16_t q = 446u; q < 510u; q += 16u) {
            if (p[q + 4] == 0x0Bu || p[q + 4] == 0x0Cu) {
                s_vol = u32(p + q + 8);
                break;
            }
        }
    }
    if (s_vol == 0u) {
        s_err = Res::NoVolume;
        PT_EXIT(s_mPt);
    }
    PT_NEED(s_mPt, p, s_vol);
    if (!parseVbr(p, s_vol)) {
        s_err = Res::NoVolume;
        PT_EXIT(s_mPt);
    }
    s_mounted = true;
    PT_END(s_mPt);
}

/* before the first change: FSInfo free count to "unknown", so no PC trusts an old count; its hint is used */
Pt s_fsPt;
bool fsinfo()
{
    uint8_t *p;
    PT_BEGIN(s_fsPt);
    if (s_fsDone || s_fsinfo == 0u) {
        PT_EXIT(s_fsPt);
    }
    PT_NEED(s_fsPt, p, s_fsinfo);
    if (u32(p) == 0x41615252u && u32(p + 484) == 0x61417272u) {
        if (clusOk(u32(p + 492))) {
            s_hint = u32(p + 492);
        }
        p32(p + 488, 0xFFFFFFFFu);
        dirty(s_fsinfo);
    }
    s_fsDone = true;
    PT_END(s_fsPt);
}

// ---------------------------------------------------------------- subroutines

Pt s_flPt;
bool flush()
{
    int i;
    PT_BEGIN(s_flPt);
    for (;;) {
        i = -1;
        for (int k = 0; k < (int)FatW::kCache; k++) {
            if (s_slot[k].valid && s_slot[k].dirty) {
                i = k;
                break;
            }
        }
        if (i < 0) {
            break;
        }
        writeBack(i);
        PT_WAIT(s_flPt, s_ioSt == IoSt::None);
        PT_OK(s_flPt);
    }
    PT_END(s_flPt);
}

/* entry name s_lkName (directory or file by s_lkDir) in the folder from cluster s_lkClus */
Pt       s_lkPt;
uint32_t s_lkClus, s_lkC, s_lkS, s_lkLba, s_lkOff, s_lkFreeLba, s_lkFreeOff, s_lkLast;
const char *s_lkName;
bool     s_lkDir, s_lkFound;
uint8_t  s_lkEnt[32];
bool lookup()
{
    uint8_t *p;
    uint32_t n;
    bool     end;
    PT_BEGIN(s_lkPt);
    s_lkFound   = false;
    s_lkFreeLba = 0u;
    s_lkC       = s_lkClus;
    s_lkS       = 0u;
    for (;;) {
        PT_NEED(s_lkPt, p, lbaOf(s_lkC) + s_lkS);
        end = false;
        for (uint32_t o = 0; o < 512u && !end; o += 32u) {
            const uint8_t *e = p + o;
            if (e[0] == 0x00u || e[0] == 0xE5u) {
                if (s_lkFreeLba == 0u) {
                    s_lkFreeLba = lbaOf(s_lkC) + s_lkS;
                    s_lkFreeOff = o;
                }
                end = e[0] == 0x00u;
                continue;
            }
            if (e[11] == 0x0Fu || (e[11] & 0x08u) != 0u || ((e[11] & 0x10u) != 0u) != s_lkDir || memcmp(e, s_lkName, 11) != 0) {
                continue;   /* long-name part, volume label, the other kind, other name */
            }
            s_lkFound = true;
            s_lkLba   = lbaOf(s_lkC) + s_lkS;
            s_lkOff   = o;
            memcpy(s_lkEnt, e, 32);
            PT_EXIT(s_lkPt);
        }
        if (end) {
            s_lkLast = s_lkC;
            PT_EXIT(s_lkPt);
        }
        if (++s_lkS < s_spc) {
            continue;
        }
        PT_NEED(s_lkPt, p, fatLba(s_lkC));
        n = fatGet(p, s_lkC);
        if (n >= kEoc) {
            s_lkLast = s_lkC;
            PT_EXIT(s_lkPt);
        }
        if (!clusOk(n)) {
            s_err = Res::NoVolume;
            PT_EXIT(s_lkPt);
        }
        s_lkC = n;
        s_lkS = 0u;
    }
    PT_END(s_lkPt);
}

/* the folder s_dir (s_hasDir) or the root: s_dirClus. s_dirFound false = no such folder */
Pt       s_dPt;
const char *s_dName;
bool     s_dHas, s_dirFound;
uint32_t s_dirClus;
bool resolveDir()
{
    PT_BEGIN(s_dPt);
    s_dirFound = true;
    s_dirClus  = s_root;
    if (!s_dHas) {
        PT_EXIT(s_dPt);
    }
    s_lkClus = s_root;
    s_lkName = s_dName;
    s_lkDir  = true;
    PT_SUB(s_dPt, s_lkPt, lookup());
    s_dirFound = s_lkFound && clusOk(entClus(s_lkEnt));
    s_dirClus  = entClus(s_lkEnt);
    PT_END(s_dPt);
}

/* a free cluster marked end-of-chain: s_alNew */
Pt       s_alPt;
uint32_t s_alLeft, s_alNew;
bool alloc()
{
    uint8_t *p;
    bool     found;
    PT_BEGIN(s_alPt);
    s_alLeft = s_alEnd;
    if (s_hint < 2u || s_hint >= s_alEnd + 2u) {
        s_hint = 2u;
    }
    for (;;) {
        PT_NEED(s_alPt, p, fatLba(s_hint));
        found = false;
        while (s_alLeft != 0u) {
            if (fatGet(p, s_hint) == 0u) {
                found = true;
                break;
            }
            s_alLeft--;
            s_hint++;
            if (s_hint >= s_alEnd + 2u) {
                s_hint = 2u;
                break;
            }
            if ((s_hint & 127u) == 0u) {
                break;   /* next FAT block */
            }
        }
        if (found) {
            break;
        }
        if (s_alLeft == 0u) {
            s_err = Res::Full;
            PT_EXIT(s_alPt);
        }
    }
    fatSet(p, s_hint, kEocW);
    dirty(fatLba(s_hint));
    s_alNew = s_hint++;
    PT_END(s_alPt);
}

/* FAT[s_sfC] = s_sfV */
Pt       s_sfPt;
uint32_t s_sfC, s_sfV;
bool setFat()
{
    uint8_t *p;
    PT_BEGIN(s_sfPt);
    PT_NEED(s_sfPt, p, fatLba(s_sfC));
    fatSet(p, s_sfC, s_sfV);
    dirty(fatLba(s_sfC));
    PT_END(s_sfPt);
}

/* frees the chain from s_fcC */
Pt       s_fcPt;
uint32_t s_fcC, s_fcLeft;
bool freeChain()
{
    uint8_t *p;
    uint32_t n;
    PT_BEGIN(s_fcPt);
    s_fcLeft = s_clusters;
    while (clusOk(s_fcC) && s_fcLeft-- != 0u) {
        PT_NEED(s_fcPt, p, fatLba(s_fcC));
        n = fatGet(p, s_fcC);
        fatSet(p, s_fcC, 0u);
        dirty(fatLba(s_fcC));
        if (s_fcC < s_hint) {
            s_hint = s_fcC;
        }
        s_fcC = n;
    }
    PT_END(s_fcPt);
}

/* 32 bytes s_seE at block s_seLba offset s_seOff */
Pt       s_sePt;
uint32_t s_seLba, s_seOff;
uint8_t  s_seE[32];
PA_COLD bool setEntry()
{
    uint8_t *p;
    PT_BEGIN(s_sePt);
    PT_NEED(s_sePt, p, s_seLba);
    memcpy(p + s_seOff, s_seE, 32);
    dirty(s_seLba);
    PT_END(s_sePt);
}

/* zeroes cluster s_zC */
Pt       s_zPt;
uint32_t s_zC, s_zS;
bool zeroClus()
{
    PT_BEGIN(s_zPt);
    for (s_zS = 0u; s_zS < s_spc; s_zS++) {
        PT_DATA(s_zPt, true, lbaOf(s_zC) + s_zS, 1u, s_zero);
    }
    PT_END(s_zPt);
}

/* a free entry in the folder last looked up: s_lkFreeLba/Off, the folder grown by a cluster when it is full */
Pt s_frPt;
PA_COLD bool freeEntry()
{
    PT_BEGIN(s_frPt);
    if (s_lkFreeLba != 0u) {
        PT_EXIT(s_frPt);
    }
    PT_SUB(s_frPt, s_alPt, alloc());
    PT_SUB(s_frPt, s_flPt, flush());
    s_zC = s_alNew;
    PT_SUB(s_frPt, s_zPt, zeroClus());
    s_sfC = s_lkLast;
    s_sfV = s_alNew;
    PT_SUB(s_frPt, s_sfPt, setFat());
    PT_SUB(s_frPt, s_flPt, flush());
    s_lkFreeLba = lbaOf(s_alNew);
    s_lkFreeOff = 0u;
    PT_END(s_frPt);
}

PA_COLD void newEntry(uint8_t *e, const char *name, uint8_t attr, uint32_t clus)
{
    memset(e, 0, 32);
    memcpy(e, name, 11);
    e[11] = attr;
    p16(e + 16, (46u << 9) | (12u << 5) | 21u);   /* created and written 2026-12-21: no clock on this core */
    p16(e + 18, (46u << 9) | (12u << 5) | 21u);
    p16(e + 24, (46u << 9) | (12u << 5) | 21u);
    setClus(e, clus);
}

// ---------------------------------------------------------------- operations

/* shared start: volume, then the folder of the file. false + s_opRes NotFound = no such folder */
Pt s_stPt;
bool start(bool change)
{
    PT_BEGIN(s_stPt);
    PT_SUB(s_stPt, s_mPt, mount());
    if (change) {
        s_rcFirst = 0u;   /* a change may reuse clusters */
        PT_SUB(s_stPt, s_fsPt, fsinfo());
    }
    s_dHas  = s_hasDir;
    s_dName = s_dir;
    PT_SUB(s_stPt, s_dPt, resolveDir());
    PT_END(s_stPt);
}

Pt s_opPt;

/* the file s_name in s_dirClus: s_lkFound, s_lkEnt */
#define FIND_FILE()                                    \
    do {                                               \
        s_lkClus = s_dirClus;                          \
        s_lkName = s_name;                             \
        s_lkDir  = false;                              \
        PT_SUB(s_opPt, s_lkPt, lookup());              \
    } while (0)

#define START(change)                                  \
    do {                                               \
        PT_SUB(s_opPt, s_stPt, start(change));         \
        if (!s_dirFound) {                             \
            s_opRes = Res::NotFound;                   \
            PT_EXIT(s_opPt);                           \
        }                                              \
    } while (0)

/* PA_COLD: once per file operation, a few passes each. Read and append carry the data: they stay in RAM */
PA_COLD bool opStat()
{
    PT_BEGIN(s_opPt);
    START(false);
    FIND_FILE();
    s_opRes = s_lkFound ? Res::Ok : Res::NotFound;
    s_size  = s_lkFound ? u32(s_lkEnt + 28) : 0u;
    PT_END(s_opPt);
}

uint32_t s_rdLeft, s_rdSec, s_rdN, s_rdLba;
uint8_t *s_rdDst;
bool opRead()
{
    uint8_t *p;
    uint32_t n, first, idx;
    PT_BEGIN(s_opPt);
    if (s_off == 0u) {
        dropCache();   /* from the card, not from what was meant to be written; every operation leaves the cache clean */
    }
    START(false);
    FIND_FILE();
    if (!s_lkFound) {
        s_opRes = Res::NotFound;
        PT_EXIT(s_opPt);
    }
    s_size = u32(s_lkEnt + 28);
    s_got  = 0u;
    if (s_off >= s_size) {
        PT_EXIT(s_opPt);
    }
    first = entClus(s_lkEnt);
    idx   = s_off >> (s_spcSh + 9u);
    if (s_rcFirst != first || s_rcIdx > idx) {
        s_rcFirst = first;
        s_rcIdx   = 0u;
        s_rcClus  = first;
    }
    while (s_rcIdx < (s_off >> (s_spcSh + 9u))) {
        if (!clusOk(s_rcClus)) {
            s_err = Res::NoVolume;
            PT_EXIT(s_opPt);
        }
        PT_NEED(s_opPt, p, fatLba(s_rcClus));
        s_rcClus = fatGet(p, s_rcClus);
        s_rcIdx++;
    }
    n         = s_size - s_off < s_max ? s_size - s_off : s_max;
    s_got     = n;
    s_rdLeft  = (n + 511u) >> 9;
    s_rdSec   = (s_off >> 9) & (s_spc - 1u);
    s_rdDst   = s_buf;
    while (s_rdLeft != 0u) {
        if (!clusOk(s_rcClus)) {
            s_err = Res::NoVolume;   /* the chain ends before the file does */
            PT_EXIT(s_opPt);
        }
        s_rdN = s_spc - s_rdSec;
        s_rdN = s_rdN < s_rdLeft ? s_rdN : s_rdLeft;
        s_rdN = s_rdN < s_maxBlk ? s_rdN : s_maxBlk;
        s_rdLba = lbaOf(s_rcClus) + s_rdSec;
        s_rdSec += s_rdN;
        while (s_rdSec == s_spc && s_rdN < s_rdLeft && s_rdN + s_spc <= s_maxBlk) {   /* clusters in a row: one command */
            PT_NEED(s_opPt, p, fatLba(s_rcClus));
            n = fatGet(p, s_rcClus);
            if (n != s_rcClus + 1u || !clusOk(n)) {
                break;
            }
            s_rcClus = n;
            s_rcIdx++;
            s_rdSec = s_rdLeft - s_rdN < s_spc ? s_rdLeft - s_rdN : s_spc;
            s_rdN += s_rdSec;
        }
        PT_DATA(s_opPt, false, s_rdLba, s_rdN, s_rdDst);
        s_rdDst += s_rdN * 512u;
        s_rdLeft -= s_rdN;
        if (s_rdSec == s_spc && s_rdLeft != 0u) {
            PT_NEED(s_opPt, p, fatLba(s_rcClus));
            s_rcClus = fatGet(p, s_rcClus);
            s_rcIdx++;
            s_rdSec = 0u;
        }
    }
    PT_END(s_opPt);
}

uint8_t s_miss;
PA_COLD bool opCreate()
{
    PT_BEGIN(s_opPt);
    s_wOpen = false;
    s_miss  = 0u;
    PT_SUB(s_opPt, s_stPt, start(true));
    if (!s_dirFound) {   /* it was made just before: read the folder once more, only to say why. The create still fails */
        PT_SUB(s_opPt, s_flPt, flush());
        dropCache();
        PT_SUB(s_opPt, s_dPt, resolveDir());
        s_miss  = s_dirFound ? 1u : 2u;
        s_opRes = Res::NotFound;
        PT_EXIT(s_opPt);
    }
    FIND_FILE();
    if (s_lkFound) {
        s_fcC = entClus(s_lkEnt);
        memcpy(s_seE, s_lkEnt, 32);
        setClus(s_seE, 0u);
        p32(s_seE + 28, 0u);
        s_seLba = s_lkLba;
        s_seOff = s_lkOff;
        PT_SUB(s_opPt, s_sePt, setEntry());
        PT_SUB(s_opPt, s_flPt, flush());
        PT_SUB(s_opPt, s_fcPt, freeChain());
    } else {
        PT_SUB(s_opPt, s_frPt, freeEntry());
        newEntry(s_seE, s_name, 0x20u, 0u);
        s_seLba = s_lkFreeLba;
        s_seOff = s_lkFreeOff;
        PT_SUB(s_opPt, s_sePt, setEntry());
    }
    PT_SUB(s_opPt, s_flPt, flush());
    s_wOpen  = true;
    s_wLba   = s_seLba;
    s_wOff   = s_seOff;
    s_wFirst = s_wLast = s_wSize = 0u;
    PT_END(s_opPt);
}

uint32_t s_apFirst, s_apLast, s_apC, s_apLba;   /* the chain this append adds; the FAT itself is its list */
uint32_t s_apK, s_apNewN, s_apLeft, s_apRoom, s_apM, s_apUsed;
bool opAppend()
{
    uint8_t *p;
    uint32_t blocks, newBlk, n;
    PT_BEGIN(s_opPt);
    if (!s_wOpen || (s_wSize & 511u) != 0u) {
        s_opRes = Res::Bad;
        PT_EXIT(s_opPt);
    }
    PT_SUB(s_opPt, s_mPt, mount());
    s_apUsed = s_wSize & ((s_spc << 9) - 1u);
    s_apRoom = s_wSize != 0u && s_apUsed != 0u ? (s_spc - (s_apUsed >> 9)) : 0u;   /* blocks free in the last cluster */
    blocks   = (s_n + 511u) >> 9;
    newBlk   = blocks > s_apRoom ? blocks - s_apRoom : 0u;
    s_apNewN = (newBlk + s_spc - 1u) >> s_spcSh;
    if (s_apNewN > FatW::kMaxNew || s_wSize + s_n < s_wSize) {
        s_opRes = Res::Bad;
        PT_EXIT(s_opPt);
    }
    s_apLeft  = blocks;
    s_apFirst = s_apLast = 0u;
    for (s_apK = 0u; s_apK < s_apNewN; s_apK++) {
        s_alPt.pc = 0u;
        PT_WAIT(s_opPt, alloc());
        if (s_err == Res::Full) {   /* give back what this append took, then say Full */
            s_err = Res::Ok;
            s_fcC = s_apFirst;
            PT_SUB(s_opPt, s_fcPt, freeChain());
            PT_SUB(s_opPt, s_flPt, flush());
            s_opRes = Res::Full;
            PT_EXIT(s_opPt);
        }
        PT_OK(s_opPt);
        if (s_apK == 0u) {
            s_apFirst = s_alNew;
        } else {
            s_sfC = s_apLast;
            s_sfV = s_alNew;
            PT_SUB(s_opPt, s_sfPt, setFat());
        }
        s_apLast = s_alNew;
    }
    PT_SUB(s_opPt, s_flPt, flush());
    if (s_apRoom != 0u && s_apLeft != 0u) {
        s_apM = s_apRoom < s_apLeft ? s_apRoom : s_apLeft;
        PT_DATA(s_opPt, true, lbaOf(s_wLast) + (s_apUsed >> 9), s_apM, const_cast<uint8_t *>(s_src));
        s_src += s_apM * 512u;
        s_apLeft -= s_apM;
    }
    s_apC = s_apFirst;
    while (s_apLeft != 0u) {
        s_apLba = lbaOf(s_apC);
        s_apM   = s_spc < s_apLeft ? s_spc : s_apLeft;
        for (;;) {   /* clusters in a row: one command */
            if (s_apM == s_apLeft) {
                break;
            }
            PT_NEED(s_opPt, p, fatLba(s_apC));
            n = fatGet(p, s_apC);
            if (!clusOk(n)) {
                s_err = Res::NoVolume;
                PT_EXIT(s_opPt);
            }
            if (n != s_apC + 1u || s_apM + s_spc > s_maxBlk) {
                s_apC = n;
                break;
            }
            s_apC = n;
            s_apM = s_apM + s_spc < s_apLeft ? s_apM + s_spc : s_apLeft;
        }
        PT_DATA(s_opPt, true, s_apLba, s_apM, const_cast<uint8_t *>(s_src));
        s_src += s_apM * 512u;
        s_apLeft -= s_apM;
    }
    if (s_apNewN != 0u && s_wFirst != 0u) {
        s_sfC = s_wLast;
        s_sfV = s_apFirst;
        PT_SUB(s_opPt, s_sfPt, setFat());
        PT_SUB(s_opPt, s_flPt, flush());
    }
    if (s_apNewN != 0u) {
        if (s_wFirst == 0u) {
            s_wFirst = s_apFirst;
        }
        s_wLast = s_apLast;
    }
    s_wSize += s_n;
    PT_NEED(s_opPt, p, s_wLba);
    setClus(p + s_wOff, s_wFirst);
    p32(p + s_wOff + 28, s_wSize);
    dirty(s_wLba);
    PT_SUB(s_opPt, s_flPt, flush());
    PT_END(s_opPt);
}

PA_COLD bool opRemove()
{
    PT_BEGIN(s_opPt);
    START(true);
    FIND_FILE();
    if (!s_lkFound) {
        s_opRes = Res::NotFound;
        PT_EXIT(s_opPt);
    }
    s_fcC = entClus(s_lkEnt);
    memcpy(s_seE, s_lkEnt, 32);
    s_seE[0] = 0xE5u;
    s_seLba  = s_lkLba;
    s_seOff  = s_lkOff;
    PT_SUB(s_opPt, s_sePt, setEntry());
    PT_SUB(s_opPt, s_flPt, flush());
    PT_SUB(s_opPt, s_fcPt, freeChain());
    PT_SUB(s_opPt, s_flPt, flush());
    PT_END(s_opPt);
}

uint8_t  s_mvEnt[32];
uint32_t s_mvLba, s_mvOff, s_mvOld;
PA_COLD bool opMove()
{
    PT_BEGIN(s_opPt);
    START(true);
    FIND_FILE();
    if (!s_lkFound) {
        s_opRes = Res::NotFound;
        PT_EXIT(s_opPt);
    }
    memcpy(s_mvEnt, s_lkEnt, 32);
    s_mvLba = s_lkLba;
    s_mvOff = s_lkOff;
    s_mvOld = 0u;
    s_dHas  = s_hasDir2;
    s_dName = s_dir2;
    PT_SUB(s_opPt, s_dPt, resolveDir());
    if (!s_dirFound) {
        s_opRes = Res::NotFound;
        PT_EXIT(s_opPt);
    }
    FIND_FILE();
    if (!s_lkFound || entClus(s_lkEnt) != entClus(s_mvEnt) || entClus(s_mvEnt) == 0u) {
        if (s_lkFound) {   /* replaced in place: the name switches from the old file to the new one in one block */
            s_mvOld = entClus(s_lkEnt);
            s_seLba = s_lkLba;
            s_seOff = s_lkOff;
        } else {
            PT_SUB(s_opPt, s_frPt, freeEntry());
            s_seLba = s_lkFreeLba;
            s_seOff = s_lkFreeOff;
        }
        memcpy(s_seE, s_mvEnt, 32);
        PT_SUB(s_opPt, s_sePt, setEntry());
        PT_SUB(s_opPt, s_flPt, flush());
    }
    memcpy(s_seE, s_mvEnt, 32);
    s_seE[0] = 0xE5u;
    s_seLba  = s_mvLba;
    s_seOff  = s_mvOff;
    PT_SUB(s_opPt, s_sePt, setEntry());
    PT_SUB(s_opPt, s_flPt, flush());
    if (s_mvOld != 0u) {
        s_fcC = s_mvOld;
        PT_SUB(s_opPt, s_fcPt, freeChain());
        PT_SUB(s_opPt, s_flPt, flush());
    }
    PT_END(s_opPt);
}

PA_COLD bool opMkdir()
{
    uint8_t *p;
    PT_BEGIN(s_opPt);
    s_hasDir = false;
    START(true);
    s_lkClus = s_root;
    s_lkName = s_name;
    s_lkDir  = true;
    PT_SUB(s_opPt, s_lkPt, lookup());
    if (s_lkFound) {
        PT_EXIT(s_opPt);
    }
    PT_SUB(s_opPt, s_frPt, freeEntry());
    s_seLba = s_lkFreeLba;
    s_seOff = s_lkFreeOff;
    PT_SUB(s_opPt, s_alPt, alloc());
    PT_SUB(s_opPt, s_flPt, flush());
    s_zC = s_alNew;
    PT_SUB(s_opPt, s_zPt, zeroClus());
    PT_NEED(s_opPt, p, lbaOf(s_zC));
    newEntry(p, ".          ", 0x10u, s_zC);
    newEntry(p + 32, "..         ", 0x10u, 0u);   /* 0 = the root */
    dirty(lbaOf(s_zC));
    PT_SUB(s_opPt, s_flPt, flush());
    newEntry(s_seE, s_name, 0x10u, s_zC);
    PT_SUB(s_opPt, s_sePt, setEntry());
    PT_SUB(s_opPt, s_flPt, flush());
    PT_END(s_opPt);
}

uint32_t s_rmC, s_rmS, s_rmLba, s_rmOff, s_rmFirst;
bool     s_rmHit, s_rmEnd;
PA_COLD bool opRmdir()
{
    uint8_t *p;
    PT_BEGIN(s_opPt);
    s_hasDir = false;
    START(true);
    s_lkClus = s_root;
    s_lkName = s_name;
    s_lkDir  = true;
    PT_SUB(s_opPt, s_lkPt, lookup());
    if (!s_lkFound) {
        s_opRes = Res::NotFound;
        PT_EXIT(s_opPt);
    }
    s_rmLba   = s_lkLba;
    s_rmOff   = s_lkOff;
    s_rmFirst = entClus(s_lkEnt);
    s_rmC     = s_rmFirst;
    s_rmS     = 0u;
    while (clusOk(s_rmC)) {
        PT_NEED(s_opPt, p, lbaOf(s_rmC) + s_rmS);
        s_rmHit = s_rmEnd = false;
        for (uint32_t o = 0; o < 512u; o += 32u) {
            uint8_t *e = p + o;
            if (e[0] == 0x00u) {
                s_rmEnd = true;
                break;
            }
            if (e[0] == 0xE5u || e[0] == '.') {
                continue;
            }
            e[0]    = 0xE5u;   /* long-name parts too; a file's chain is freed after its entry is gone */
            s_fcC   = e[11] == 0x0Fu ? 0u : entClus(e);
            s_rmHit = true;
            dirty(lbaOf(s_rmC) + s_rmS);
            break;
        }
        if (s_rmHit) {
            PT_SUB(s_opPt, s_flPt, flush());
            PT_SUB(s_opPt, s_fcPt, freeChain());
            continue;   /* the same block again */
        }
        if (s_rmEnd) {
            break;
        }
        if (++s_rmS < s_spc) {
            continue;
        }
        PT_NEED(s_opPt, p, fatLba(s_rmC));
        s_rmC = fatGet(p, s_rmC);
        s_rmS = 0u;
        if (s_rmC >= kEoc) {
            break;
        }
    }
    PT_SUB(s_opPt, s_flPt, flush());
    PT_NEED(s_opPt, p, s_rmLba);
    p[s_rmOff] = 0xE5u;
    dirty(s_rmLba);
    PT_SUB(s_opPt, s_flPt, flush());
    s_fcC = s_rmFirst;
    PT_SUB(s_opPt, s_fcPt, freeChain());
    PT_SUB(s_opPt, s_flPt, flush());
    PT_END(s_opPt);
}

/* s_off files passed over, then the entries into s_buf, s_max bytes at most */
uint32_t s_lsLeft;
bool opList()
{
    uint8_t *p;
    PT_BEGIN(s_opPt);
    dropCache();   /* from the card */
    START(false);
    s_lkC    = s_dirClus;
    s_lkS    = 0u;
    s_lsLeft = 65536u / 16u;   /* blocks of the longest folder: a chain that runs in a circle ends here */
    for (;;) {
        PT_NEED(s_opPt, p, lbaOf(s_lkC) + s_lkS);
        for (uint32_t o = 0; o < 512u; o += 32u) {
            const uint8_t *e = p + o;
            if (e[0] == 0x00u) {
                PT_EXIT(s_opPt);
            }
            if (e[0] == 0xE5u || (e[11] & 0x18u) != 0u) {
                continue;   /* deleted, long-name part, volume label, folder */
            }
            if (s_off != 0u) {
                s_off--;
                continue;
            }
            if (s_got + 32u > s_max) {
                PT_EXIT(s_opPt);
            }
            memcpy(s_buf + s_got, e, 32);
            s_got += 32u;
        }
        if (++s_lkS < s_spc) {
            continue;
        }
        PT_NEED(s_opPt, p, fatLba(s_lkC));
        s_lkC = fatGet(p, s_lkC);
        s_lkS = 0u;
        if (s_lkC >= kEoc) {
            PT_EXIT(s_opPt);
        }
        s_lsLeft -= s_spc < s_lsLeft ? s_spc : s_lsLeft;
        if (!clusOk(s_lkC) || s_lsLeft == 0u) {
            s_err = Res::NoVolume;
            PT_EXIT(s_opPt);
        }
    }
    PT_END(s_opPt);
}

bool opRun()
{
    switch (s_op) {
    case Op::Stat:   return opStat();
    case Op::Read:   return opRead();
    case Op::Create: return opCreate();
    case Op::Append: return opAppend();
    case Op::Remove: return opRemove();
    case Op::Move:   return opMove();
    case Op::Mkdir:  return opMkdir();
    case Op::Rmdir:  return opRmdir();
    case Op::List:   return opList();
    default:         return true;
    }
}

void pump()
{
    if (s_busy && s_ioSt == IoSt::None && opRun()) {
        if (s_err != Res::Ok) {   /* the cache may hold changes that never reached the card */
            dropCache();
            s_mounted = s_fsDone = false;
            s_wOpen   = false;
        }
        s_res  = s_err != Res::Ok ? s_err : s_opRes;
        s_busy = false;
        s_op   = Op::None;
    }
}

bool begin(Op op, const char *dir, const char *name)
{
    if (s_busy || s_work == nullptr) {
        return false;
    }
    s_op     = op;
    s_busy   = true;
    s_err    = Res::Ok;
    s_opRes  = Res::Ok;
    s_res    = Res::Busy;
    s_size   = s_got = 0u;
    s_hasDir = dir != nullptr;
    if (dir) {
        memcpy(s_dir, dir, 11);
    }
    if (name) {
        memcpy(s_name, name, 11);
    }
    s_opPt.pc = 0u;
    return true;
}

}  // namespace

namespace FatW {

void init(uint8_t *work, uint16_t maxBlocks)
{
    s_work   = work;
    s_zero   = work + kCache * 512u;
    memset(s_zero, 0, 512);
    s_maxBlk = maxBlocks == 0u ? 1u : maxBlocks;
    s_busy   = false;
    s_ioSt   = IoSt::None;
    unmount();
}

void unmount()
{
    dropCache();
    s_mounted = s_fsDone = s_wOpen = false;
    s_rcFirst = 0u;
}

bool stat(const char *dir, const char *name) { return begin(Op::Stat, dir, name); }

bool read(const char *dir, const char *name, uint32_t off, uint8_t *buf, uint32_t max)
{
    if ((off & 511u) != 0u || (max & 511u) != 0u || max == 0u || !begin(Op::Read, dir, name)) {
        return false;
    }
    s_off = off;
    s_buf = buf;
    s_max = max;
    return true;
}

bool create(const char *dir, const char *name) { return begin(Op::Create, dir, name); }

bool append(const uint8_t *buf, uint32_t n)
{
    if (!begin(Op::Append, nullptr, nullptr)) {
        return false;
    }
    s_src = buf;
    s_n   = n;
    return true;
}

bool remove(const char *dir, const char *name) { return begin(Op::Remove, dir, name); }

bool move(const char *dir, const char *name, const char *toDir)
{
    if (!begin(Op::Move, dir, name)) {
        return false;
    }
    s_hasDir2 = toDir != nullptr;
    if (toDir) {
        memcpy(s_dir2, toDir, 11);
    }
    return true;
}

bool mkdir(const char *name) { return begin(Op::Mkdir, nullptr, name); }
bool rmdir(const char *name) { return begin(Op::Rmdir, nullptr, name); }

bool list(uint32_t from, uint8_t *buf, uint32_t max)
{
    if (!begin(Op::List, nullptr, nullptr)) {
        return false;
    }
    s_off = from;
    s_buf = buf;
    s_max = max;
    return true;
}


bool want(Io &io)
{
    pump();
    if (s_ioSt != IoSt::Want) {
        return false;
    }
    io     = s_io;
    s_ioSt = IoSt::Issued;
    return true;
}

void done(bool ok)
{
    if (s_ioSt != IoSt::Issued) {
        return;
    }
    s_ioSt = IoSt::None;
    if (s_ioSlot < 0) {
        if (!ok) {
            s_err = Res::IoError;
        }
        return;
    }
    Slot &s = s_slot[s_ioSlot];
    if (!ok) {
        s_err   = Res::IoError;
        s.valid = false;
        return;
    }
    if (!s_io.write) {
        s.valid = true;
        s.dirty = false;
        s.seq   = ++s_tick;
        return;
    }
    if (isFat(s.lba) && ++s_ioCopy < s_nf) {   /* the same block into every FAT copy */
        s_io.lba = s.lba + s_ioCopy * s_fatSz;
        s_ioSt   = IoSt::Want;
        return;
    }
    s.dirty = false;
}

Res result()
{
    pump();
    return s_busy ? Res::Busy : s_res;
}

uint32_t size() { return s_size; }
uint32_t got() { return s_got; }
uint8_t  dirMiss() { return s_miss; }

}  // namespace FatW
