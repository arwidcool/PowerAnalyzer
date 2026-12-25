/*
 * v3f/SdFile.cpp - see SdFile.h.
 */
#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/SdFile.h"

#include <string.h>

#include "shared_mailbox.hpp"
#include "v3f/Fat32.h"
#include "v3f/Play.h"
#include "v3f/SdCard.h"
#include "v3f/SdFonts.h"
#include "v3f/SdIo.h"

#include "board_config.h"

namespace {

alignas(16) uint8_t s_sector[512];
bool                s_busy, s_held;
bool                s_card;           /* waits for the card: it is set up again for this file */
char                s_name[12];
uint32_t            s_max;

void end(Mbox::File st)
{
    s_busy = false;
    s_held = st == Mbox::kFileReady;
    mboxFence();
    g_mailbox.disp.file_state = (uint8_t)st;
}

Mbox::File fromFat(Fat32::Status s)
{
    switch (s) {
    case Fat32::Status::NoVolume: return Mbox::kFileNoCard;
    case Fat32::Status::NoFile:   return Mbox::kFileNoFile;
    case Fat32::Status::TooBig:   return Mbox::kFileTooBig;
    default:                      return Mbox::kFileReadError;
    }
}

}  // namespace

namespace SdFile {

bool start(const char *name83, uint32_t maxBytes)
{
    if (s_busy) {
        return false;
    }
    if (Play::active() || !SdFonts::finished() || SdCard::state() == SdCard::State::Reading || SdIo::busy()) {
        g_mailbox.disp.file_state = Mbox::kFileNone;   /* not a result left from an earlier file */
        return false;
    }
    SharedDisp &d = g_mailbox.disp;
    d.file_addr   = 0u;
    d.file_bytes  = 0u;
    s_held        = false;
    if (SdCard::state() != SdCard::State::Ready && SdCard::state() != SdCard::State::Init && !SdCard::again()) {
        end(Mbox::kFileNoCard);
        return true;
    }
    memcpy(s_name, name83, 11u);
    s_max  = (maxBytes + 511u) & ~511u;
    s_card = true;
    s_busy       = true;
    s_held       = true;
    d.file_state = Mbox::kFileLoading;
    return true;
}

void release()
{
    if (!s_busy) {
        s_held                    = false;
        g_mailbox.disp.file_state = Mbox::kFileNone;
    }
}

void task()
{
    if (!s_busy || SdCard::state() == SdCard::State::Reading) {
        return;
    }
    bool ok;
    if (s_card) {
        if (SdCard::state() == SdCard::State::Init) {
            return;
        }
        s_card = false;
        if (SdCard::state() != SdCard::State::Ready) {
            end(SdCard::state() == SdCard::State::Failed ? Mbox::kFileReadError : Mbox::kFileNoCard);
            return;
        }
        (void)SdCard::readDone(ok);   /* a read left over from before */
        Fat32::begin(s_name, Play::ring(), s_max, s_sector, CFG_SD_MAX_BLOCKS);
        return;
    }
    if (SdCard::readDone(ok)) {
        Fat32::done(ok);
    }
    const Fat32::Status st = Fat32::status();
    if (st == Fat32::Status::Done) {
        uint8_t *const p = Play::ring();
        uint32_t       n = Fat32::size();
        while ((n & 3u) != 0u) {   /* at most 3 bytes: the buffer holds whole 512 B blocks */
            p[n++] = 0xFFu;
        }
        SharedDisp &d = g_mailbox.disp;
        d.file_addr   = (uint32_t)(uintptr_t)p;
        d.file_bytes  = n;
        end(n != 0u ? Mbox::kFileReady : Mbox::kFileNoFile);
        return;
    }
    if (st != Fat32::Status::Busy) {
        end(fromFat(st));
        return;
    }
    Fat32::Read r;
    if (Fat32::want(r) && !SdCard::read(r.lba, r.n, r.dst)) {
        Fat32::done(false);
    }
}

bool held() { return s_held; }
bool busy() { return s_busy; }

}  // namespace SdFile

#endif  /* CH32H417 && Core_V3F */
