/*
 * v3f/SdIo.cpp - see SdIo.h.
 */
#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/SdIo.h"

#include <string.h>

#include "shared_mailbox.hpp"
#include "v3f/FatW.h"
#include "v3f/Panel.h"
#include "v3f/Play.h"
#include "v3f/SdCard.h"
#include "v3f/SdFile.h"
#include "v3f/SdFonts.h"
#include "v3f/SdTest.h"
#include "v3f/SdSpill.h"
#include "system/Arduino_h417.h"

#include "board_config.h"

namespace {


static_assert(CFG_WEB_IO_BYTES % 512u == 0u && CFG_WEB_IO_BYTES / 512u <= CFG_SD_MAX_BLOCKS, "whole blocks, one command");

SharedSdIo          s_io;              /* V3F data RAM, shared SRAM: V5F reads and writes it by the turn rule */
/* 512: no block of the folder cache crosses a 64 KB line. One that does is written right too (26.353) */
alignas(512) uint8_t s_work[FatW::kWork];
const char          kUpd[11] = {'U', 'P', 'D', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};

uint32_t s_seq;      /* the request being served */
bool     s_run;      /* a FatW operation runs */
bool     s_xfer;     /* its block transfer is on the card */
/* Every single block (FAT, folder, FSInfo) is read back and compared before the operation goes on: a wrong one is an error
 * at once, not a damaged volume later. File data goes out in more blocks and is read back by its SHA-256 (net/WebUpdate). */
alignas(512) uint8_t s_back[512];
const uint8_t      *s_src;      /* the block just written; nullptr = nothing to compare */
bool                s_checking; /* the transfer on the card is its read back */
bool                s_differs;

/* Write-behind. An append with more of the file to come (off != 0) is copied into a page and answered at once; the pages
 * go to the card in order, one append each. While one is written the other fills, so one append takes all that came in
 * the meantime: the five FAT and folder blocks an append costs are paid per up to 64 KB, not per 8 KB. Every other
 * request, and the last append of a file, waits until the pages are on the card: the order on the card is the order of
 * the requests. An error is kept for the next append. The pages lie in the clip player's ring. */
constexpr uint32_t kPage = 65536u;   /* whole 64 KB pages of RAM: SdCard::write() refuses the one of its s_away */
static_assert(CFG_PLAY_PIECES * CFG_PLAY_PIECE_BLOCKS * 512u >= 3u * kPage - 16u, "two whole pages in the ring wherever it lies");
static_assert(kPage / 512u <= CFG_SD_MAX_BLOCKS && kPage / 512u <= FatW::kMaxNew && kPage % CFG_WEB_IO_BYTES == 0u, "a page is one append");
uint32_t s_pageLen[2];
uint8_t  s_fill;     /* the page being filled */
bool     s_behind;   /* the FatW operation that runs is a page */
uint8_t  s_late;     /* WebStore::Res of a page that failed, 0 = none */

uint8_t *page(uint8_t k) { return (uint8_t *)(((uintptr_t)Play::ring() + kPage - 1u) & ~(uintptr_t)(kPage - 1u)) + k * kPage; }
bool     pending() { return s_behind || s_pageLen[s_fill] != 0u; }

uint32_t s_wantMs;   /* the last append that wanted the pages: the ring is asked back from the stream for that long */
bool     s_want;

bool     s_mounted;  /* FatW has a volume: forgotten when the card is out or failed */

uint32_t s_asked;    /* the request that had the card set up again */

bool     s_ready;    /* a card is in and set up: counts arrivals into s_io.cards */

/* another user of the card or of the clip player's ring; kSdWaitNone = none */
uint8_t otherUser()
{
    if (!SdFonts::finished()) {
        return Mbox::kSdWaitFonts;
    }
    if (Play::active()) {
        return Mbox::kSdWaitClip;
    }
    if (SdFile::busy() || Panel::fileWaiting()) {
        return Mbox::kSdWaitPanelFile;   /* the panel firmware update: its turn first */
    }
#if PA_TEST_SCREENS
    if (SdTest::running()) {
        return Mbox::kSdWaitTest;
    }
#endif
    return Mbox::kSdWaitNone;
}

/* who holds the card now; kSdWaitNone = free for a web operation */
uint8_t cardUser() { return SdCard::state() != SdCard::State::Ready ? (uint8_t)Mbox::kSdWaitCard : otherUser(); }

uint32_t s_lba;      /* of the last block transfer */

/* keeps what failed, for the console */
void note(uint8_t res)
{
    const uint8_t op = s_io.op;
    if (res == 1u || (res == 2u && op != 3u && op != 4u)) {   /* Ok; NotFound is an answer but for create and append */
        return;
    }
    s_io.fails    = s_io.fails + 1u;
    s_io.failLba  = s_lba;
    s_io.failOp   = op;
    s_io.failRes  = res;
    s_io.failCard = (uint8_t)SdCard::state();
    s_io.failMiss = s_differs ? (uint8_t)3u : op == 3u ? FatW::dirMiss() : (uint8_t)0u;
    for (uint8_t i = 0; i < 11u; i++) {
        s_io.failName[i] = s_io.name[i];
    }
}

void finish(uint8_t res)
{
    note(res);
    s_io.res  = res;
    s_io.size = FatW::size();
    s_io.got  = FatW::got();
    s_io.ops  = s_io.ops + 1u;
    s_run     = false;
    s_io.state = Mbox::kSdIoIdle;
    s_io.why   = Mbox::kSdWaitNone;
    mboxFence();
    s_io.ack = s_seq;   /* the fields and buf are V5F's again */
}

bool startOp()
{
    char name[11];
    for (uint8_t i = 0; i < 11u; i++) {
        name[i] = s_io.name[i];
    }
    const char *dir  = s_io.dir == 1u ? kUpd : nullptr;
    const char *dir2 = s_io.dir2 == 1u ? kUpd : nullptr;
    switch (s_io.op) {
    case 1: return FatW::stat(dir, name);
    case 2: return FatW::read(dir, name, s_io.off, s_io.buf, s_io.len < CFG_WEB_IO_BYTES ? s_io.len : CFG_WEB_IO_BYTES);
    case 3: return FatW::create(dir, name);
    case 4: return s_io.len <= CFG_WEB_IO_BYTES && FatW::append(s_io.buf, s_io.len);
    case 5: return FatW::remove(dir, name);
    case 6: return FatW::move(dir, name, dir2);
    case 7: return FatW::mkdir(name);
    case 8: return FatW::rmdir(name);
    case 9: return FatW::list(s_io.off, s_io.buf, s_io.len < CFG_WEB_IO_BYTES ? s_io.len : CFG_WEB_IO_BYTES);
    default: return false;
    }
}

/* before a FatW operation */
void prepare()
{
    bool ok;
    (void)SdCard::readDone(ok);   /* a completion left over from another card user */
    s_mounted  = true;
    s_xfer     = false;
    s_src      = nullptr;
    s_checking = false;
    s_differs  = false;
}

/* a page failed, or the card went: what is not written yet is dropped, and the file is closed */
void lost(uint8_t res)
{
    s_late = res;
    s_pageLen[0] = s_pageLen[1] = 0u;
    FatW::unmount();
    s_mounted = false;
}

bool behind() { return s_io.op == 4u && s_io.off != 0u && s_io.len != 0u && s_io.len <= CFG_WEB_IO_BYTES && s_io.len % 512u == 0u; }

/* the append of the request into the page being filled. false = no room yet */
bool take()
{
    const uint32_t n = s_io.len, at = s_pageLen[s_fill];
    if (at + n > kPage) {
        return false;
    }
    memcpy(page(s_fill) + at, s_io.buf, n);
    s_pageLen[s_fill] = at + n;
    s_seq             = s_io.seq;
    finish(1u);   /* WebStore::Res::Ok */
    return true;
}

/* the FatW operation that runs: its transfers one after another, then its end */
void step()
{
    if (s_xfer) {
        bool ok;
        if (!SdCard::readDone(ok)) {
            return;
        }
        s_xfer = false;
        if (s_checking) {
            s_checking = false;
            s_differs  = ok && memcmp(s_back, s_src, sizeof(s_back)) != 0;
            ok         = ok && !s_differs;
        } else if (ok && s_src != nullptr) {
            s_checking = SdCard::read(s_lba, 1u, s_back);
            if (s_checking) {
                s_xfer = true;
                return;
            }
            ok = false;   /* the card left Ready */
        }
        s_src = nullptr;
        if (!ok) {
            s_io.ioErrors = s_io.ioErrors + 1u;
        }
        FatW::done(ok);
    }
    FatW::Io r;
    while (!s_xfer && FatW::want(r)) {
        s_lba  = r.lba;
        s_src  = r.write && r.n == 1u ? r.buf : nullptr;
        s_xfer = r.write ? SdCard::write(r.lba, r.n, r.buf) : SdCard::read(r.lba, r.n, r.buf);
        if (!s_xfer) {
            s_io.ioErrors = s_io.ioErrors + 1u;
            s_io.refused  = s_io.refused + 1u;
            FatW::done(false);   /* the card left Ready: the operation ends with IoError */
        }
    }
    const FatW::Res res = FatW::result();
    if (s_xfer || res == FatW::Res::Busy) {
        return;
    }
    if (res != FatW::Res::Ok && res != FatW::Res::NotFound && res != FatW::Res::Full) {
        s_mounted = false;   /* FatW unmounts on an error */
    }
    if (!s_behind) {
        finish((uint8_t)res);
        return;
    }
    s_behind              = false;
    s_pageLen[s_fill ^ 1u] = 0u;
    if (res != FatW::Res::Ok) {
        lost((uint8_t)res);
    }
}

/* the request V5F posted, if there is one: started, answered, or left waiting */
void request()
{
    const uint32_t seq = s_io.seq;
    if (seq == s_io.ack) {
        return;
    }
    if (pending()) {   /* the card is at work on the pages: a further append joins them, all else comes after them */
        mboxFence();
        if (!behind() || otherUser() != Mbox::kSdWaitNone || !take()) {
            s_io.why   = Mbox::kSdWaitNone;
            s_io.state = Mbox::kSdIoRunning;
        }
        return;
    }
    if (SdCard::state() == SdCard::State::NoCard || SdCard::state() == SdCard::State::Failed ||
        SdCard::state() == SdCard::State::Off) {
        if (s_asked != seq && SdCard::again()) {   /* put back meanwhile? one setup for this request, it waits */
            s_asked    = seq;
            s_io.why   = Mbox::kSdWaitCard;
            s_io.state = Mbox::kSdIoQueued;
            return;
        }
        s_seq = seq;
        finish(SdCard::state() == SdCard::State::Failed ? 5u : 7u);   /* WebStore::Res::IoError, NoCard */
        return;
    }
    mboxFence();
    if (s_io.cancel == seq) {   /* V5F took it back before it started: answered, nothing done */
        s_seq = seq;
        finish(8u);   /* WebStore::Res::Cancelled */
        return;
    }
    if (s_io.op != 4u) {
        s_late = 0u;   /* that file is given up: what follows is not about it */
    } else if (s_late != 0u) {
        s_seq = seq;
        finish(s_late);
        return;
    }
    const uint8_t user = cardUser();
    if (user != Mbox::kSdWaitNone) {   /* queued: V5F sees why and how long, the next pass looks again */
        s_io.why   = user;
        s_io.state = Mbox::kSdIoQueued;
        return;
    }
    if (behind()) {   /* until the stream has given the ring back, the appends go one by one */
        s_want   = true;
        s_wantMs = millis();
    }
    if (behind() && Play::ringFree() && !SdFile::held() && SdSpill::ringMine() && take()) {   /* held: the panel firmware lies in the ring */
        return;
    }
    s_seq      = seq;
    s_io.state = Mbox::kSdIoRunning;
    s_io.why   = Mbox::kSdWaitNone;
    prepare();
    s_run = true;
    if (!startOp()) {
        finish(6u);   /* WebStore::Res::Bad */
        return;
    }
    step();
}

}  // namespace

namespace SdIo {

void begin()
{
    FatW::init(s_work, CFG_SD_MAX_BLOCKS);
    s_io.seq = s_io.ack = 0u;
    mboxFence();
    g_mailbox.disp.sd_io = (uint32_t)(uintptr_t)&s_io;
}

bool busy() { return s_run || pending(); }
uint32_t ringEnd() { return (uint32_t)(uintptr_t)page(1u) + kPage; }

bool xfer() { return s_xfer; }
bool wantsRing() { return s_want || pending(); }

void task()
{
    if (SdSpill::xfer()) {
        return;
    }
    if (busy() || s_behind) {   /* parts of FatW lie in flash: V5F writes none from here to the next Panel::updatePass() (board/FwBoard still()) */
        g_mailbox.disp.ram = 0u;
        mboxFence();
    }
    if (s_want && millis() - s_wantMs > CFG_WEB_IO_RING_MS) {
        s_want = false;
    }
    const SdCard::State st = SdCard::state();
    if (st == SdCard::State::Ready && !s_ready) {
        s_io.cards = s_io.cards + 1u;   /* a card came: V5F finishes a cut update on it (WebUpdate::boot) */
        s_ready    = true;
    } else if (st != SdCard::State::Ready && st != SdCard::State::Reading) {
        s_ready = false;   /* Reading is the same card at work: counted as gone, each transfer started the boot check again */
    }
    if (s_run || s_behind) {
        step();
    }
    if (!s_ready && !s_run && !s_behind) {   /* card out or failed: read the volume again next time */
        if (s_pageLen[s_fill] != 0u) {
            lost(st == SdCard::State::Failed ? 5u : 7u);   /* WebStore::Res::IoError, NoCard */
        } else if (s_mounted) {
            FatW::unmount();
            s_mounted = false;
        }
    }
    if (!s_run) {
        request();
    }
    if (!s_run && !s_behind && s_pageLen[s_fill] != 0u && SdCard::state() == SdCard::State::Ready) {
        prepare();
        s_behind = FatW::append(page(s_fill), s_pageLen[s_fill]);
        if (s_behind) {
            s_fill ^= 1u;
            step();
        }
    }
}

}  // namespace SdIo

#endif
