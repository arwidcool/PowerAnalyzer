/*
 * net/FwUpdate.cpp - see FwUpdate.h. One resumable function per job (include/pt.h), like net/WebUpdate.
 */
#include "net/FwUpdate.h"

#include <string.h>

#include "board_config.h"
#include "boot_map.h"
#include "fw_file.h"
#include "fw_state.h"
#include "net/Hash.h"
#include "net/WebStore.h"
#include "pa_cold.h"
#include "panel_crc.h"
#include "pt.h"
#include "system/Fmt.h"

#ifdef __GNUC__
#define FW_ONCE __attribute__((noinline))   /* one copy in flash */
#define FW_ITCM __attribute__((section(".itcmdata")))   /* not zeroed, CPU only, whole words: data RAM is short */
#else
#define FW_ONCE
#define FW_ITCM
#endif

namespace {

using FwUpdate::Stage;
using WebStore::Op;
using WebStore::Res;

constexpr uint8_t kWho = WebStore::kFwWho;
PA_COLD_DATA const char kFile[]  = "FW      PAF";
PA_COLD_DATA const char kFlag[]  = "FWPANEL FLG";
PA_COLD_DATA const char kPanel[] = CFG_PANEL_FILE_NAME;
PA_COLD_DATA const char kOld[]   = "PANELOLDBIN";
constexpr uint32_t kPage = BOOT_PAGE_BYTES, kChunk = BOOT_SECTOR;
static_assert(CFG_WEB_IO_BYTES == BOOT_SECTOR, "one card piece is one flash sector");

FwUpdate::Port s_p;
enum class Job : uint8_t { None, Check, Main, Loader, Panel, Start, Back };
Job      s_job;
Pt       s_pt, s_subPt;
Stage    s_stage;
uint8_t  s_what, s_asked, s_pct;
char     s_err[72];
bool     s_held, s_started, s_op, s_sum, s_bad, s_back;
WebStore::Req s_req;
Res      s_r;
uint32_t s_size, s_got, s_at, s_off, s_k, s_n3, s_n5, s_crc, s_t0, s_len, s_crcOut;
uint8_t  s_i;
FwFile::Head   s_f;        /* of FW.PAF, checked: s_ready */
struct Flag {
    FwFile::Part part;
    uint32_t     withRec;   /* only beside the main firmware with this record CRC */
    uint32_t     phase;     /* 0, or missing: from a firmware before 0.1.103 */
};
constexpr uint32_t kKept = 1u, kGoesBack = 2u, kGivenUp = 5u,   /* from kGoesBack on: starts that tried it */
                   kFlagShort = sizeof(FwFile::Part) + 4u;
Flag           s_flag;     /* of FWPANEL.FLG */
const char    *s_why;
FwState::Head  s_h;
bool     s_ready;
Hash::Sha256   s_sha;
FW_ITCM uint32_t s_table[FwState::kTableWords];

const WebStore::Port *P() { return WebStore::port(); }

PA_COLD void put(char *d, uint32_t n, const char *s)
{
    uint32_t i = 0;
    for (Fmt::Text t(s); i + 1u < n && *t != '\0'; ++t) {
        d[i++] = *t;
    }
    d[i] = '\0';
}

PA_COLD void fail(const char *why)
{
    put(s_err, sizeof(s_err), why);
    s_stage = Stage::Failed;
}

PA_COLD void drop()
{
    s_held = false;
    WebStore::give(kWho);
}

PA_COLD const char *cardText(Res r)
{
    switch (r) {
    case Res::NoCard:
    case Res::NoVolume: return "No SD card.";
    case Res::Full:     return "SD card full.";
    case Res::NotFound: return "File not on the card.";
    default:            return "SD card error.";
    }
}

PA_COLD FW_ONCE const FwFile::Part *part(uint32_t kind)
{
    for (uint32_t i = 0; s_ready && i < s_f.parts; i++) {
        if (s_f.part[i].kind == kind) {
            return &s_f.part[i];
        }
    }
    return nullptr;
}

PA_COLD FW_ONCE uint32_t crcWords(const void *p, uint32_t bytes) { return PanelCrc::words(PanelCrc::kInit, (const uint8_t *)p, bytes / 4u); }

/* The check of one sector, include/fw_state.h: CRC32 plus the sum of the words */
PA_COLD FW_ONCE uint32_t checkOf(const void *p)
{
    uint32_t sum = 0u;
    for (uint32_t i = 0; i < kChunk / 4u; i++) {
        sum += ((const uint32_t *)p)[i];
    }
    return crcWords(p, kChunk) + sum;
}

/* ---------------------------------------------------------------- the file */

PA_COLD uint32_t most(uint32_t kind)
{
    switch (kind) {
    case FwFile::kV3f:    return BOOT_V5F_ADDR - BOOT_REC_ADDR;
    case FwFile::kV5f:    return BOOT_APP_END - BOOT_V5F_ADDR;
    case FwFile::kPanel:  return CFG_PANEL_IMG_MAX;
    case FwFile::kLoader: return kPage + BOOT_LDR2_CODE;
    case FwFile::kPics:   return FwState::kPicsBytes;
    default:              return 0u;
    }
}

/* The head in the card buffer. nullptr = good, and in s_f. */
PA_COLD const char *readHead(uint32_t fileBytes)
{
    memcpy(&s_f, P()->buf, sizeof(s_f));
    if (fileBytes < sizeof(s_f) || s_f.magic != FwFile::kMagic) {
        return "Not a firmware file.";
    }
    if (s_f.crc != crcWords(&s_f, sizeof(s_f) - 4u)) {
        return "File damaged.";
    }
    if (s_f.format != FwFile::kFormat) {
        return "File too new for this firmware.";
    }
    if (strncmp(s_f.board, CFG_FW_BOARD, sizeof(s_f.board)) != 0) {
        return "File is for another board.";
    }
    if (s_f.fileBytes != fileBytes) {
        return "File cut short.";
    }
    uint32_t kinds = 0u, end = sizeof(s_f);
    bool     good = s_f.parts >= 1u && s_f.parts <= FwFile::kParts && s_f.version[sizeof(s_f.version) - 1u] == '\0';
    for (uint32_t i = 0; good && i < s_f.parts; i++) {
        const FwFile::Part &p = s_f.part[i];
        good = p.kind >= 1u && p.kind <= FwFile::kPics && (kinds & 1u << p.kind) == 0u && p.off >= end && (p.off & 511u) == 0u &&
               p.bytes != 0u && (p.bytes & 3u) == 0u && p.bytes <= most(p.kind) && p.off <= fileBytes && p.bytes <= fileBytes - p.off &&
               p.version[sizeof(p.version) - 1u] == '\0';
        kinds |= 1u << p.kind;
        end = p.off + p.bytes;
    }
    if (!good || ((kinds & 1u << FwFile::kV3f) != 0u) != ((kinds & 1u << FwFile::kV5f) != 0u) ||
        (kinds & (1u << FwFile::kV3f | 1u << FwFile::kPics)) == 1u << FwFile::kV3f) {
        return "File damaged.";
    }
    return nullptr;
}

/* ---------------------------------------------------------------- card and sums, waited for in RAM */

PA_COLD FW_ONCE void card(Op op, const char *name, uint32_t off, uint32_t len)
{
    s_req     = WebStore::Req{};
    s_req.op  = op;
    s_req.dir = WebStore::kRoot;
    memcpy(s_req.name, name, 11);
    s_req.off = off;
    s_req.len = len;
    s_started = false;
    s_op      = true;
}

// clang-format off
#define CARD(pt, o, nm, at, n)                                                                       \
    do {                                                                                             \
        card((o), (nm), (at), (n));                                                                  \
        PT_WAIT(pt, !s_op);                                                                          \
    } while (0)
#define FAIL(why) do { fail(why); PT_EXIT(s_pt); } while (0)
#define SUM(pt)   do { s_at = 0u; s_sum = true; PT_WAIT(pt, !s_sum); } while (0)   /* s_got bytes of the buffer into s_sha and s_crc */
// clang-format on

void cardStep()
{
    if (!s_started) {
        if (!P()->start(s_req)) {
            return;
        }
        s_started = true;
    }
    s_r  = P()->poll(s_size, s_got);
    s_op = s_r == Res::Busy;
}

void sumStep()   /* a piece a pass */
{
    const uint32_t left = s_got - s_at, k = left < CFG_FW_SUM_PASS ? left : CFG_FW_SUM_PASS;
    Hash::sha256Add(s_sha, P()->buf + s_at, k);
    s_crc = PanelCrc::words(s_crc, P()->buf + s_at, k / 4u);
    s_at += k;
    s_sum = s_at < s_got;
}

/* Part s_i of FW.PAF, the piece at s_off, into the buffer. s_got is its bytes, not the card's whole blocks. */
PA_COLD bool piece()
{
    PT_BEGIN(s_subPt);
    CARD(s_subPt, Op::Read, kFile, s_f.part[s_i].off + s_off, kChunk);
    if (s_r == Res::Ok) {
        const uint32_t left = s_f.part[s_i].bytes - s_off, want = left < kChunk ? left : kChunk;
        s_r   = s_got >= want ? Res::Ok : Res::IoError;
        s_got = want;
    }
    PT_END(s_subPt);
}

/* ---------------------------------------------------------------- jobs */

PA_COLD bool jobCheck()
{
    PT_BEGIN(s_pt);
    s_stage = Stage::Check;
    s_pct   = 0u;
    s_ready = false;
    CARD(s_pt, Op::Read, kFile, 0u, 512u);
    if (s_r != Res::Ok) {
        FAIL(cardText(s_r));
    }
    if (const char *no = readHead(s_size)) {
        FAIL(no);
    }
    for (s_i = 0u; s_i < s_f.parts; s_i++) {
        Hash::sha256Begin(s_sha);
        s_crc = PanelCrc::kInit;
        for (s_off = 0u; s_off < s_f.part[s_i].bytes; s_off += s_got) {
            PT_CALL(s_pt, s_subPt, piece());
            if (s_r != Res::Ok) {
                FAIL(cardText(s_r));
            }
            SUM(s_pt);
            s_pct = (uint8_t)((s_f.part[s_i].off + s_off) / (s_f.fileBytes / 100u + 1u));
        }
        {
            uint8_t dig[32];
            Hash::sha256End(s_sha, dig);
            if (memcmp(dig, s_f.part[s_i].sha, 32) != 0 || s_crc != s_f.part[s_i].crc) {
                FAIL("File damaged.");
            }
        }
    }
    s_ready = true;
    s_stage = Stage::Ready;
    PT_END(s_pt);
}

const uint8_t *flashAt(uint32_t a) { return s_p.flash + a; }

PA_COLD FW_ONCE void prog(uint32_t addr, const void *from) { s_bad = !s_p.program(addr, from); }

/* One page or one erase, in a pass of its own, and only while the display core says it is out of the flash: a page of the web app may be
 * asked from the card between two of ours. true in the pass after it. s_bad: the flash did not take it. */
bool s_wrote;
PA_COLD bool flashStep(uint32_t addr, const void *from)   /* nullptr: erase */
{
    if (s_wrote) {
        s_wrote = false;
        return true;
    }
    if (s_p.still == nullptr || s_p.still()) {
        if (from == nullptr) {
            s_bad = !s_p.erase(addr);
        } else {
            prog(addr, from);
        }
        s_wrote = true;
    }
    return false;
}
#define PROG(addr, from) PT_WAIT(s_pt, flashStep((addr), (from)))
#define ERASE(addr)      PT_WAIT(s_pt, flashStep((addr), nullptr))

/* How far the panel is, on show as the main board's steps. true = over, s_k says how */
PA_COLD bool panelStep()
{
    s_k     = s_p.panelState(s_why, s_pct);
    s_stage = s_k == FwUpdate::kPanelRestart ? Stage::Restart : s_k == FwUpdate::kPanelTrial ? Stage::Trial : Stage::Panel;
    return s_k == FwUpdate::kPanelDone || s_k == FwUpdate::kPanelFailed || s_k == FwUpdate::kPanelUntouched;
}

/* FWPANEL.FLG: what the panel gets once this is over */
PA_COLD bool writeFlag()
{
    PT_BEGIN(s_subPt);
    CARD(s_subPt, Op::Create, kFlag, 0u, 0u);
    if (s_r == Res::Ok) {
        memcpy(P()->buf, &s_flag, sizeof(s_flag));
        CARD(s_subPt, Op::Append, kFlag, 0u, sizeof(s_flag));
    }
    PT_END(s_subPt);
}

PA_COLD bool isQuiet() { return (s_p.quiet == nullptr || s_p.quiet(true)) && (s_p.still == nullptr || s_p.still()); }

/* Before every restart: the page and the display see it, and every setting is saved. s_why: why it may not be now */
PA_COLD bool leave()
{
    PT_BEGIN(s_subPt);
    s_t0    = s_p.ms();
    s_stage = Stage::Restart;
    s_pct   = 100u;
    PT_WAIT(s_subPt, s_p.ms() - s_t0 >= CFG_FW_SHOW_MS && (s_p.settled() || s_p.ms() - s_t0 >= CFG_FW_PANEL_MS));
    s_why = s_p.blocked();
    PT_END(s_subPt);
}
#define LEAVE() do { PT_CALL(s_pt, s_subPt, leave()); if (s_why != nullptr) { FAIL(s_why); } } while (0)

PA_COLD bool jobMain()
{
    PT_BEGIN(s_pt);
    s_stage = Stage::Copy;
    s_what  = FwUpdate::kMain;
    s_pct   = 0u;
    PT_WAIT(s_pt, isQuiet());
    ERASE(BOOT_STATE_ADDR);   /* first: a half written staging never counts */
    if (s_bad) {
        FAIL("Flash error. Nothing was changed.");
    }
    CARD(s_pt, Op::Remove, kFlag, 0u, 0u);   /* one left over from an older file */
    CARD(s_pt, Op::Remove, kOld, 0u, 0u);    /* a cut in the flag below puts nothing back */
    for (volatile uint32_t &w : s_table) {
        w = 0u;
    }
    {
        const uint32_t *const r = (const uint32_t *)flashAt(BOOT_REC_ADDR);
        const uint32_t o3 = r[1] + kPage, o5 = r[3], n3 = part(FwFile::kV3f)->bytes, n5 = part(FwFile::kV5f)->bytes;
        s_n3 = ((n3 > o3 ? n3 : o3) + kChunk - 1u) / kChunk;
        s_n5 = ((n5 > o5 ? n5 : o5) + kChunk - 1u) / kChunk;
    }
    if (s_n3 + s_n5 > BOOT_STAGE_SECTORS || s_n3 > (BOOT_V5F_ADDR - BOOT_REC_ADDR) / kChunk || s_n5 > (BOOT_APP_END - BOOT_V5F_ADDR) / kChunk) {
        FAIL("Firmware too large.");
    }
    memset(&s_h, 0, sizeof(s_h));
    for (s_k = 0u; s_k < s_n3 + s_n5; s_k++) {
        s_i   = (uint8_t)(part(s_k < s_n3 ? FwFile::kV3f : FwFile::kV5f) - s_f.part);
        s_off = (s_k < s_n3 ? s_k : s_k - s_n3) * kChunk;
        if (s_off == 0u) {
            s_crc = PanelCrc::kInit;   /* of the part, over its pieces */
        }
        s_got = 0u;
        if (s_off < s_f.part[s_i].bytes) {
            PT_CALL(s_pt, s_subPt, piece());
            if (s_r != Res::Ok) {
                FAIL(cardText(s_r));
            }
            SUM(s_pt);
            if (s_off + s_got == s_f.part[s_i].bytes && s_crc != s_f.part[s_i].crc) {
                FAIL("File changed on the card.");
            }
        }
        memset(P()->buf + s_got, 0xFF, kChunk - s_got);
        if (s_k == 0u) {
            s_h.newRec = ((const uint32_t *)P()->buf)[BOOT_REC_WORDS - 1u];
            s_h.oldRec = ((const uint32_t *)flashAt(BOOT_REC_ADDR))[BOOT_REC_WORDS - 1u];
            memcpy(s_h.newVer, (const uint32_t *)P()->buf + BOOT_REC_VER_WORD, sizeof(s_h.newVer) - 1u);
            memcpy(s_h.oldVer, (const uint32_t *)flashAt(BOOT_REC_ADDR) + BOOT_REC_VER_WORD, sizeof(s_h.oldVer) - 1u);
        }
        PT_YIELD(s_pt);
        s_table[s_k] = checkOf(P()->buf);
        PT_YIELD(s_pt);
        s_table[BOOT_STAGE_SECTORS + s_k] = checkOf(flashAt(FwState::sectorAddr(s_n3, s_k)));
        ERASE(BOOT_STAGE_ADDR + s_k * kChunk);
        for (s_at = 0u; s_at < kChunk && !s_bad; s_at += kPage) {
            PROG(BOOT_STAGE_ADDR + s_k * kChunk + s_at, P()->buf + s_at);
        }
        if (s_bad || checkOf(flashAt(BOOT_STAGE_ADDR + s_k * kChunk)) != s_table[s_k]) {
            FAIL("Flash error. The old firmware stays.");
        }
        s_pct = (uint8_t)((s_k + 1u) * 98u / (s_n3 + s_n5));
    }
    s_i   = (uint8_t)(part(FwFile::kPics) - s_f.part);
    s_off = 0u;
    PT_CALL(s_pt, s_subPt, piece());
    if (s_r != Res::Ok) {
        FAIL(cardText(s_r));
    }
    memset(P()->buf + s_got, 0, kChunk - s_got);
    for (s_at = 0u; s_at < FwState::kPicsBytes && !s_bad; s_at += kPage) {
        PROG(BOOT_STATE_ADDR + FwState::kPicsAt + s_at, P()->buf + s_at);
    }
    for (s_at = 0u; s_at < sizeof(s_table) && !s_bad; s_at += kPage) {
        PROG(BOOT_STATE_ADDR + kPage + s_at, (const uint8_t *)s_table + s_at);
    }
    if (s_bad) {
        FAIL("Flash error. The old firmware stays.");
    }
    if ((s_asked & FwUpdate::kPanel) != 0u) {
        s_flag = Flag{*part(FwFile::kPanel), s_h.newRec, 0u};
        PT_CALL(s_pt, s_subPt, writeFlag());
        if (s_r != Res::Ok) {
            FAIL(cardText(s_r));
        }
    }
    s_h.magic     = FwState::kMagic;
    s_h.v3Sectors = s_n3;
    s_h.v5Sectors = s_n5;
    s_h.tableCrc  = crcWords(s_table, sizeof(s_table));
    s_h.crc       = crcWords(&s_h, sizeof(s_h) - 4u);
    LEAVE();
    PROG(BOOT_STATE_ADDR, &s_h);   /* from here the loader swaps */
    if (s_bad) {
        FAIL("Flash error. The old firmware stays.");
    }
    s_p.restart(BOOT_REQ_START);
    PT_END(s_pt);
}

PA_COLD bool jobLoader()
{
    PT_BEGIN(s_pt);
    s_stage = Stage::Copy;
    s_what  = FwUpdate::kLoader;
    s_pct   = 0u;
    PT_WAIT(s_pt, isQuiet());
    s_i     = (uint8_t)(part(FwFile::kLoader) - s_f.part);
    s_off   = 0u;
    s_crc   = PanelCrc::kInit;
    PT_CALL(s_pt, s_subPt, piece());
    if (s_r != Res::Ok) {
        FAIL(cardText(s_r));
    }
    SUM(s_pt);
    {
        const uint32_t *const h = (const uint32_t *)P()->buf;
        if (s_crc != s_f.part[s_i].crc || h[1] != BOOT_LDR_MAGIC || h[2] != s_got - kPage || h[0] != crcWords(h + 1, s_got - 4u)) {
            FAIL("File damaged.");
        }
    }
    s_k = s_got;
    memset(P()->buf + s_got, 0xFF, kChunk - s_got);
    ERASE(BOOT_LDR2_ADDR);
    for (s_at = (s_k + kPage - 1u) & ~(kPage - 1u); s_at != 0u && !s_bad; s_at -= kPage) {   /* the head last */
        PROG(BOOT_LDR2_ADDR + s_at - kPage, P()->buf + s_at - kPage);
        s_pct = (uint8_t)(100u - s_at * 100u / kChunk);
    }
    if (s_bad || memcmp(flashAt(BOOT_LDR2_ADDR), P()->buf, s_k) != 0) {
        FAIL("Flash error. The old loader stays.");
    }
    LEAVE();
    s_p.restart(BOOT_REQ_LDR2);   /* one start through it, under the watchdog */
    PT_END(s_pt);
}

/* s_len bytes of a file, from 'at' on, as a file of their own, read back. s_r and s_crc say how it went. */
PA_COLD bool copy(const char *from, uint32_t at, const char *to)
{
    PT_BEGIN(s_subPt);
    CARD(s_subPt, Op::Create, to, 0u, 0u);
    for (s_back = false;; s_back = true) {
        s_crcOut = s_crc;
        s_crc    = PanelCrc::kInit;
        for (s_off = 0u; s_r == Res::Ok && s_off < s_len; s_off += s_k) {
            CARD(s_subPt, Op::Read, s_back ? to : from, s_back ? s_off : at + s_off, kChunk);
            s_k   = s_len - s_off < kChunk ? s_len - s_off : kChunk;
            s_r   = s_r == Res::Ok && s_got < s_k ? Res::IoError : s_r;
            s_got = s_k;
            SUM(s_subPt);
            if (!s_back && s_r == Res::Ok) {
                CARD(s_subPt, Op::Append, to, s_len - s_off - s_k, s_k);
            }
        }
        if (s_back) {
            break;
        }
    }
    if (s_r == Res::Ok && s_crc != s_crcOut) {
        s_r = Res::IoError;
    }
    PT_END(s_subPt);
}

/* s_flag says what. As the main board (owner 12-30): the firmware that runs is kept, the new one is copied, restarts and is looked at; if it
 * is not good the kept one goes back. PANEL.BIN is what the panel gets, PANELOLD.BIN the one before. */
PA_COLD bool jobPanel()
{
    PT_BEGIN(s_pt);
    s_stage = Stage::Panel;
    s_what  = FwUpdate::kPanel;
    s_pct   = 0u;
    if (s_flag.phase < kGoesBack) {
        if (!s_ready) {   /* after a restart: the head again */
            CARD(s_pt, Op::Read, kFile, 0u, 512u);
            s_ready = s_r == Res::Ok && readHead(s_size) == nullptr;
        }
        if (part(FwFile::kPanel) == nullptr || memcmp(part(FwFile::kPanel), &s_flag.part, sizeof(s_flag.part)) != 0) {
            CARD(s_pt, Op::Remove, kFlag, 0u, 0u);
            FAIL("Front panel: file changed on the card.");
        }
        if (s_flag.phase == 0u) {
            CARD(s_pt, Op::Read, kPanel, 0u, 512u);
            s_len = s_size;
            if (s_r == Res::Ok && s_len != 0u) {
                PT_CALL(s_pt, s_subPt, copy(kPanel, 0u, kOld));
                if (s_r != Res::Ok) {
                    FAIL(cardText(s_r));
                }
            }
            s_flag.phase = kKept;
        }
    }
    for (;;) {
        PT_CALL(s_pt, s_subPt, writeFlag());   /* a power cut from here on: the next start goes on */
        if (s_flag.phase >= kGoesBack) {
            CARD(s_pt, Op::Read, kOld, 0u, 512u);
            s_len = s_size;
            if (s_r == Res::Ok) {
                PT_CALL(s_pt, s_subPt, copy(kOld, 0u, kPanel));
            }
        } else if (s_r == Res::Ok) {
            s_len = s_flag.part.bytes;
            PT_CALL(s_pt, s_subPt, copy(kFile, s_flag.part.off, kPanel));
            if (s_r == Res::Ok && s_crc != s_flag.part.crc) {
                s_r = Res::IoError;
            }
        }
        if (s_r != Res::Ok) {
            if (s_flag.phase >= kGoesBack) {   /* nothing kept */
                s_k = FwUpdate::kPanelFailed;
                if (s_err[0] == '\0') {
                    put(s_err, sizeof(s_err), "Front panel: no answer");
                }
                break;
            }
            FAIL(cardText(s_r));
        }
        drop();   /* PanelLink has the file read by the display core */
        s_t0 = s_p.ms();
        PT_WAIT(s_pt, (s_bad = !s_p.panelStart()) == false || s_p.ms() - s_t0 >= CFG_FW_PANEL_MS);
        if (s_bad && s_flag.phase >= kGoesBack) {
            FAIL("Front panel busy.");   /* it may have none that runs: every start tries again */
        }
        if (s_bad) {
            put(s_err, sizeof(s_err), "Front panel busy.");
            s_k = FwUpdate::kPanelUntouched;
        } else {
            s_why = nullptr;
            PT_WAIT(s_pt, panelStep());
            if (s_k == FwUpdate::kPanelDone) {
                break;
            }
            put(s_err, sizeof(s_err), "Front panel: ");
            put(s_err + 13, sizeof(s_err) - 13u, s_why != nullptr ? s_why : "no answer");
        }
        if (s_flag.phase >= kGoesBack) {
            break;
        }
        if (s_k == FwUpdate::kPanelUntouched) {   /* PANEL.BIN is again what runs, or the next try would keep the new one as the one before */
            CARD(s_pt, Op::Read, kOld, 0u, 512u);
            s_len = s_size;
            if (s_r == Res::Ok) {
                PT_CALL(s_pt, s_subPt, copy(kOld, 0u, kPanel));
            }
            break;
        }
        s_flag.phase = kGoesBack;
    }
    if (s_flag.phase >= kGoesBack) {
        if (s_k == FwUpdate::kPanelDone) {
            put(s_err, sizeof(s_err), "New firmware did not start. The old one is back.");
        } else if (s_r == Res::Ok && ++s_flag.phase < kGivenUp) {
            PT_CALL(s_pt, s_subPt, writeFlag());   /* the next two starts try again to put the old one back */
            s_stage = Stage::Failed;
            PT_EXIT(s_pt);
        }
    }
    CARD(s_pt, Op::Remove, kFlag, 0u, 0u);
    s_pct   = 100u;
    s_stage = s_err[0] == '\0' ? Stage::Done : Stage::Failed;
    PT_END(s_pt);
}

/* ---------------------------------------------------------------- after a start */

const uint32_t *stateAt() { return (const uint32_t *)flashAt(BOOT_STATE_ADDR); }

PA_COLD bool stateValid()
{
    const FwState::Head &h = *(const FwState::Head *)stateAt();
    return s_p.dual && h.magic == FwState::kMagic && h.crc == crcWords(&h, sizeof(h) - 4u) && !FwState::readLog(stateAt()).has(FwState::kDrop);
}

/* In, and not confirmed: the loader still puts the one before back */
PA_COLD bool onTrial(uint32_t bits) { return (bits & (1u << FwState::kDone | 1u << FwState::kGood | 1u << FwState::kBackDone)) == 1u << FwState::kDone; }

/* The firmware before this one is in the staging area, whole as far as its table says. */
PA_COLD const char *before()
{
    if (!stateValid()) {
        return nullptr;
    }
    const FwState::Head &h = *(const FwState::Head *)stateAt();
    const FwState::Log   l = FwState::readLog(stateAt());
    return l.has(FwState::kGood) && !l.back() && l.free != 0u ? h.oldVer : nullptr;
}

PA_COLD bool addLog(FwState::Entry e)
{
    for (uint8_t n = 0; n < 3u; n++) {
        const uint32_t p = FwState::readLog(stateAt()).free;
        uint32_t       w[FwState::kPageWords];
        for (uint32_t &x : w) {
            x = FwState::kLog | e;
        }
        if (p != 0u && s_p.program(BOOT_STATE_ADDR + p * kPage, w)) {
            return true;
        }
    }
    return false;
}

/* The firmware before again: the log entry is a flash write like all others, so the display core leaves the flash first */
PA_COLD bool jobBack()
{
    PT_BEGIN(s_pt);
    LEAVE();
    PT_WAIT(s_pt, isQuiet());
    if (!addLog(FwState::kBackAsked)) {
        FAIL("Flash error. Restart to try again.");
    }
    s_p.restart(BOOT_REQ_START);
    PT_END(s_pt);
}

PA_COLD bool jobStart()   /* once the card is there or is not */
{
    PT_BEGIN(s_pt);
    s_what = FwUpdate::kMain;
    if (s_p.dual && (s_p.note & 3u) == 3u) {   /* through the second loader, on trial */
        s_what  = FwUpdate::kLoader;
        s_stage = Stage::Trial;
        s_t0    = s_p.ms();
        PT_WAIT(s_pt, s_p.unwell() == nullptr || s_p.ms() - s_t0 >= CFG_FW_WELL_MS);
        PT_WAIT(s_pt, s_p.still == nullptr || s_p.still());   /* as before kGood below: the display core reads flash until it says so. Without
                                                               * it 1 start of 17 hung here, and the first loader came back [V] 12-28 */
        {
            uint32_t w[FwState::kPageWords];
            for (uint32_t &x : w) {
                x = *(const uint32_t *)flashAt(BOOT_LDR2_ADDR);
            }
            s_bad = s_p.unwell() != nullptr || !s_p.program(BOOT_LDR2_OK_ADDR, w);
        }
        if (s_bad) {
            FAIL("Loader not confirmed. The old one stays.");
        }
        s_stage = Stage::Done;
        PT_EXIT(s_pt);
    }
    if (stateValid()) {
        s_k = FwState::readLog(stateAt()).bits;
        if (onTrial(s_k)) {
            s_stage = Stage::Trial;
            s_pct   = 0u;
            s_t0    = s_p.ms();
            PT_WAIT(s_pt, (s_pct = (uint8_t)((s_p.ms() - s_t0) * 100u / CFG_FW_TRIAL_MS)) >= 100u);
            PT_WAIT(s_pt, s_p.unwell() == nullptr || s_p.ms() - s_t0 >= CFG_FW_WELL_MS);
            if (const char *no = s_p.unwell()) {
                FAIL(no);   /* not confirmed: two more starts, then the loader puts the old one back */
            }
            PT_WAIT(s_pt, s_p.still == nullptr || s_p.still());
            if (!addLog(FwState::kGood)) {
                FAIL("Flash error. Restart to try again.");
            }   /* still Trial: a panel update may follow */
        } else if ((s_k & 1u << FwState::kBackDone) != 0u && (s_k & 1u << FwState::kSeen) == 0u) {
            PT_WAIT(s_pt, s_p.still == nullptr || s_p.still());   /* as for kGood above: no flash write while the display core reads flash */
            (void)addLog(FwState::kSeen);
            CARD(s_pt, Op::Remove, kFlag, 0u, 0u);   /* the panel stays with the old one too */
            if ((s_k & 1u << FwState::kBackAsked) != 0u) {
                s_stage = Stage::Done;
                PT_EXIT(s_pt);
            }
            FAIL((s_k & 1u << FwState::kBackNoStart) != 0u ? "New firmware did not start. The old one is back."
                 : (s_k & 1u << FwState::kBackDamaged) != 0u ? "Copy damaged. The old firmware stays."
                                                             : "Flash error. The old firmware is back.");
        }
    }
    CARD(s_pt, Op::Read, kFlag, 0u, 512u);
    if (s_r == Res::Ok && (s_size == sizeof(s_flag) || s_size == kFlagShort)) {
        s_flag.phase = 0u;
        memcpy(&s_flag, P()->buf, s_size);
        s_asked = FwUpdate::kPanel;
        if (s_flag.withRec != ((const uint32_t *)flashAt(BOOT_REC_ADDR))[BOOT_REC_WORDS - 1u]) {
            s_asked = 0u;   /* the main firmware it belongs to did not go in */
        }
    }
    if (s_r == Res::Ok && s_size == 0u) {   /* power went while it was written, the panel may have none that runs: the kept one goes in */
        CARD(s_pt, Op::Read, kOld, 0u, 512u);
        if (s_r == Res::NotFound) {
            s_r = Res::Ok;   /* none kept: the panel was not touched yet */
        } else {
            s_flag.phase = kGoesBack;
            s_asked      = FwUpdate::kPanel;
        }
    }
    if (s_r == Res::Ok && s_asked == 0u) {
        CARD(s_pt, Op::Remove, kFlag, 0u, 0u);
    }
    if (s_stage == Stage::Trial && s_asked == 0u) {
        s_stage = Stage::Done;
    }
    PT_END(s_pt);
}

PA_COLD bool runJob()
{
    switch (s_job) {
    case Job::Check:  return jobCheck();
    case Job::Main:   return jobMain();
    case Job::Loader: return jobLoader();
    case Job::Panel:  return jobPanel();
    case Job::Start:  return jobStart();
    case Job::Back:   return jobBack();
    default:          return true;
    }
}

bool waiting()   /* in RAM, every pass of a job. The first card operation takes the card, drop() or the end gives it back */
{
    if (s_op) {
        s_held = s_held || WebStore::take(kWho);
        if (s_held) {
            cardStep();
        }
    }
    if (s_sum) {
        sumStep();
    }
    return s_op || s_sum;
}

PA_COLD void run(Job j)
{
    s_job  = j;
    s_pt.pc = 0u;
    s_op = s_sum = s_held = s_wrote = false;
    s_err[0] = '\0';
}

PA_COLD void ended()
{
    const Job j = s_job;
    s_job = Job::None;
    drop();
    if (j == Job::Start && s_asked == FwUpdate::kPanel && s_stage != Stage::Failed) {
        run(Job::Panel);
    }
    s_asked = 0u;
}

PA_COLD_DATA const char *const kStage[] = {"idle", "check", "ready", "copy", "restart", "trial", "panel", "done", "failed"};
PA_COLD const char *whatText() { return s_what == FwUpdate::kPanel ? "panel" : s_what == FwUpdate::kLoader ? "loader" : "main"; }

}  // namespace

namespace FwUpdate {

PA_COLD void begin(const Port &p)
{
    s_p     = p;
    s_stage = Stage::Idle;
    s_ready = false;
    s_asked = s_what = 0u;
    s_t0    = p.ms();
    run(Job::Start);
}

/* Only while an update runs. */
PA_COLD_SEC static void work()
{
    if (P() == nullptr) {   /* the display core is not up yet, or gone */
        if (s_job == Job::Start && s_p.ms() - s_t0 < CFG_FW_WELL_MS) {
            return;
        }
    }
    if (P() != nullptr && waiting()) {
        return;
    }
    if (runJob()) {
        ended();
        if (s_p.quiet != nullptr) {
            (void)s_p.quiet(false);
        }
    }
}

void task()
{
    if (s_job != Job::None) {
        work();
    }
}

PA_COLD const char *check()
{
    if (busy()) {
        return "Update running.";
    }
    if (P() == nullptr) {
        return "No SD card.";
    }
    run(Job::Check);
    s_stage = Stage::Check;
    return nullptr;
}

PA_COLD const char *start(uint8_t what)
{
    if (busy()) {
        return "Update running.";
    }
    if (stateValid() && onTrial(FwState::readLog(stateAt()).bits)) {   /* staging now would take this one for the one before: no way back */
        return "New firmware not confirmed. Restart the unit.";
    }
    if (!s_ready || s_stage != Stage::Ready) {
        return "No checked file.";
    }
    if (what == 0u || what > kLoader || ((what & kMain) != 0u && part(FwFile::kV5f) == nullptr) ||
        ((what & kPanel) != 0u && part(FwFile::kPanel) == nullptr) || (what == kLoader && part(FwFile::kLoader) == nullptr)) {
        return "Not in the file.";
    }
    if ((what & (kMain | kLoader)) != 0u && !s_p.dual) {
        return "Flash too small.";
    }
    if (s_p.clear != nullptr) {
        s_p.clear();
    }
    if (const char *no = s_p.blocked()) {
        return no;
    }
    s_asked = what;
    if ((what & kMain) != 0u) {
        run(Job::Main);
    } else if (what == kLoader) {
        run(Job::Loader);
    } else {
        s_flag  = Flag{*part(FwFile::kPanel), ((const uint32_t *)flashAt(BOOT_REC_ADDR))[BOOT_REC_WORDS - 1u], 0u};
        s_asked = 0u;
        run(Job::Panel);
    }
    s_stage = Stage::Copy;
    return nullptr;
}

PA_COLD const char *back()
{
    if (busy()) {
        return "Update running.";
    }
    if (before() == nullptr) {
        return "No earlier firmware.";
    }
    if (s_p.clear != nullptr) {
        s_p.clear();
    }
    if (const char *no = s_p.blocked()) {
        return no;
    }
    run(Job::Back);
    s_what  = kMain;
    s_stage = Stage::Restart;
    return nullptr;
}

PA_COLD void seen()
{
    if (s_job == Job::None && (s_stage == Stage::Done || s_stage == Stage::Failed)) {
        s_stage  = Stage::Idle;
        s_err[0] = '\0';
    }
}

bool        busy() { return s_job != Job::None || s_stage == Stage::Restart; }
const char *holds()
{
    return s_stage == Stage::Copy || s_stage == Stage::Restart || s_stage == Stage::Panel || s_stage == Stage::Trial ? "firmware update running" : nullptr;
}
Stage       stage() { return s_stage; }
uint8_t     percent() { return s_pct > 100u ? 100u : s_pct; }
PA_COLD Now now() { return Now{kStage[(uint8_t)s_stage], whatText(), s_err, percent()}; }

PA_COLD const char *status()
{
    static char b[CFG_FW_STATUS];
    char       *d = b, *const end = b + sizeof(b);
    const auto  s = [&](const char *t) {
        for (Fmt::Text x(t); *x != '\0' && d < end - 1; ++x) {
            *d++ = *x;
        }
    };
    const auto str = [&](const char *key, const char *t) {
        s(",\"");
        s(key);
        s("\":\"");
        for (Fmt::Text x(t); *x != '\0' && d < end - 1; ++x) {   /* the reason of FwBoard lies folded in flash */
            *d++ = *x == '"' || *x == '\\' || (uint8_t)*x < 0x20u ? '?' : *x;   /* a version out of a file */
        }
        s("\"");
    };
    const auto num = [&](const char *key, uint32_t v) {
        char t[11];
        uint8_t n = 0;
        do {
            t[n++] = (char)('0' + v % 10u);
            v /= 10u;
        } while (v != 0u);
        s(",\"");
        s(key);
        s("\":");
        while (n != 0u && d < end - 1) {
            *d++ = t[--n];
        }
    };
    char       pv[8] = "";
    const char *no = s_p.blocked(), *old = before();
    s_p.panelVersion(pv);
    s("{\"ok\":true");
    str("stage", kStage[(uint8_t)s_stage]);
    str("what", whatText());
    num("pct", percent());
    str("err", s_err);
    str("fw", s_p.version);
    str("panel", pv);
    num("loader", s_p.note != 0u ? s_p.note >> 4 & 0xFFFu : 0u);
    str("back", old != nullptr ? old : "");
    str("hold", no != nullptr ? no : "");
    num("flash", s_p.dual ? 960u : 480u);
    if (s_ready) {
        str("file", s_f.version);
        const FwFile::Part *p = part(FwFile::kPanel), *l = part(FwFile::kLoader);
        str("filePanel", p != nullptr ? p->version : "");
        str("fileLoader", l != nullptr ? l->version : "");
    }
    s("}");
    *d = '\0';
    return b;
}

}  // namespace FwUpdate
