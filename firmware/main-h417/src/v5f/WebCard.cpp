/*
 * v5f/WebCard.cpp - see WebCard.h.
 */
#include "v5f/WebCard.h"

#include "board_config.h"
#include "pa_cold.h"
#include "net/WebStore.h"
#include "shared_mailbox.hpp"
#include "system/Hal.h"

namespace {

SharedSdIo     *s_io;
WebStore::Port  s_port;
uint32_t        s_seq;        /* the last request posted */
uint32_t        s_startMs;    /* when it was posted */
uint32_t        s_lookUs;     /* last look at the block */
uint32_t        s_runMs;      /* when V3F was first seen running it */
uint8_t         s_seen;       /* Mbox::SdIoState last seen for this request */
uint8_t         s_why;        /* Mbox::SdIoWait last seen while queued */
bool            s_late;       /* the last request timed out: V3F's turn until it acks */

PA_COLD bool start(const WebStore::Req &r)
{
    SharedSdIo &b = *s_io;
    if (b.seq != s_seq) {   /* V3F started again and cleared the block */
        s_seq = b.ack;
        b.seq = s_seq;
    }
    if (b.ack != s_seq) {
        return false;   /* V3F still has the turn (a late answer to a timed-out request) */
    }
    s_late = false;
    b.op   = (uint8_t)r.op;
    b.dir  = r.dir;
    b.dir2 = r.dir2;
    for (uint8_t i = 0; i < 11u; i++) {
        b.name[i] = r.name[i];
    }
    b.off = r.off;
    b.len = r.len;
    mboxFence();
    b.seq     = ++s_seq;
    s_seen    = Mbox::kSdIoIdle;
    s_startMs = Hal::millis();
    s_lookUs  = Hal::micros();
    return true;
}

WebStore::Res poll(uint32_t &size, uint32_t &got)
{
    SharedSdIo &b = *s_io;
    if ((uint32_t)(Hal::micros() - s_lookUs) < CFG_WEB_IO_POLL_US) {
        return WebStore::Res::Busy;   /* the card takes far longer than this: no tight look at shared SRAM */
    }
    s_lookUs = Hal::micros();
    if (b.ack != s_seq) {
        /* Waiting is no error: queued behind a clip or the panel update it waits as long as they run (the caller
           decides: a page file gives up with 503, an update step waits). Bounds only for a card side that never
           looks at it, and for one operation that runs too long. */
        const uint8_t  st  = b.state;
        const uint32_t now = Hal::millis();
        if (st == Mbox::kSdIoRunning && s_seen != Mbox::kSdIoRunning) {
            s_runMs = now;
        }
        s_seen = st == Mbox::kSdIoIdle ? s_seen : st;
        s_why  = st == Mbox::kSdIoQueued ? b.why : s_why;
        const bool gone = s_seen == Mbox::kSdIoIdle && (uint32_t)(now - s_startMs) >= CFG_WEB_IO_TIMEOUT_MS;
        const bool hung = s_seen == Mbox::kSdIoRunning && (uint32_t)(now - s_runMs) >= CFG_WEB_IO_RUN_MS;
        if (!gone && !hung) {
            return WebStore::Res::Busy;
        }
        s_late = true;   /* say so; the next start waits for V3F's ack */
        size = got = 0u;
        return WebStore::Res::IoError;
    }
    mboxFence();
    size = b.size;
    got  = b.got;
    return (WebStore::Res)b.res;
}

uint8_t queued(uint32_t &ms)
{
    ms = (uint32_t)(Hal::millis() - s_startMs);
    return s_seen == Mbox::kSdIoQueued ? (s_why != 0u ? s_why : (uint8_t)Mbox::kSdWaitCard) : 0u;   /* as poll() last saw it */
}

void cancel()
{
    s_io->cancel = s_seq;   /* V3F answers Cancelled if it has not started it, else its result */
}

uint32_t cards() { return s_io->cards; }

}  // namespace

namespace WebCard {

void task()
{
    if (s_io != nullptr) {
        return;
    }
    const SharedDisp &d = g_mailbox.disp;
    if (d.magic != CFG_MBOX_MAGIC || d.sd_io == 0u) {
        return;
    }
    s_io            = reinterpret_cast<SharedSdIo *>((uintptr_t)d.sd_io);
    s_seq           = s_io->seq;   /* never written here: a request V3F still runs (V5F restarted alone) keeps its turn
                                      until V3F acks it; writing seq = ack made V3F run the stale block again (review 12-21) */
    s_port.start    = start;
    s_port.poll     = poll;
    s_port.buf      = s_io->buf;
    s_port.bufBytes = CFG_WEB_IO_BYTES;
    s_port.queued   = queued;
    s_port.cancel   = cancel;
    s_port.cards    = cards;
    WebStore::attach(&s_port);
}

}  // namespace WebCard
