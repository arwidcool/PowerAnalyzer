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
#include "v3f/SdSpill.h"
#include "pa_cold.h"

#include "board_config.h"

namespace {

alignas(16) uint8_t s_sector[512];
bool                s_busy, s_held;
bool                s_card;           /* waits for the card: it is set up again for this file */
char                s_name[12];
uint32_t            s_max;
bool                s_local;          /* load(): for this core, not for V5F */
uint8_t             s_got;            /* its Mbox::File */
uint32_t            s_gotN;

void end(Mbox::File st)
{
    s_busy = false;
    if (s_local) {
        s_got = (uint8_t)st;
        return;
    }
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

namespace {

/* start() and load(): the card is asked the same way; local = for this core, so V5F is told nothing */
bool begin(const char *name83, uint32_t maxBytes, bool local)
{
    if (s_busy) {
        return false;
    }
    /* held: the panel firmware lies in the ring until V5F has taken it */
    if (Play::active() || !SdFonts::finished() || SdCard::state() == SdCard::State::Reading || SdIo::busy() ||
        (local && (s_held || !Play::ringFree()))) {
        if (!local) {
            g_mailbox.disp.file_state = Mbox::kFileNone;   /* not a result left from an earlier file */
        }
        return false;
    }
    s_local = local;
    if (local) {
        s_got  = Mbox::kFileLoading;
        s_gotN = 0u;
    } else {
        SharedDisp &d = g_mailbox.disp;
        d.file_addr   = 0u;
        d.file_bytes  = 0u;
        s_held        = false;
    }
    if (SdCard::state() != SdCard::State::Ready && SdCard::state() != SdCard::State::Init && !SdCard::again()) {
        end(Mbox::kFileNoCard);
        return true;
    }
    memcpy(s_name, name83, 11u);
    s_max  = (maxBytes + 511u) & ~511u;
    s_card = true;
    s_busy = true;
    if (!local) {
        s_held                    = true;
        g_mailbox.disp.file_state = Mbox::kFileLoading;
    }
    return true;
}

}  // namespace

namespace SdFile {

bool start(const char *name83, uint32_t maxBytes) { return begin(name83, maxBytes, false); }

PA_COLD bool load(const char *name83, uint32_t maxBytes) { return begin(name83, maxBytes, true); }

PA_COLD uint8_t loaded(const uint8_t *&data, uint32_t &n)
{
    data = Play::ring();
    n    = s_gotN;
    const uint8_t st = s_got;
    s_got = st == Mbox::kFileLoading ? st : (uint8_t)Mbox::kFileNone;   /* taken: the caller copies it in this pass */
    return st;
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
        if (SdCard::state() == SdCard::State::Init || !SdSpill::ringMine()) {   /* the stream gives the ring back first */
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
        if (s_local) {
            s_gotN = n;
        } else {
            SharedDisp &d = g_mailbox.disp;
            d.file_addr   = (uint32_t)(uintptr_t)p;
            d.file_bytes  = n;
        }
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

bool held() { return s_held || s_busy || (s_local && s_got == Mbox::kFileReady); }   /* the ring is being written, or holds a file not taken yet */
bool busy() { return s_busy; }
bool reading() { return s_busy && !s_card; }

}  // namespace SdFile

#endif  /* CH32H417 && Core_V3F */
