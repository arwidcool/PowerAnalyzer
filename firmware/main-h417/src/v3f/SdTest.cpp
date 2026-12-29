/*
 * v3f/SdTest.cpp - what makes the card pause in a write, see SdTest.h. Every way writes the waiting line's part of the card once, 176 chunks
 * of 22 KB, no file lies there (SdSpill). The bytes are what the clip ring holds: only the time counts.
 * Not in RAM but for task()'s first look: the firmware updater needs the card, so it waits for the end of this (SdIo: kSdWaitTest).
 */
#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/SdTest.h"

#include "system/Arduino_h417.h"

#include "board_config.h"
#include "pa_cold.h"
#include "shared_mailbox.hpp"
#include "v3f/Play.h"
#include "v3f/SdCard.h"
#include "v3f/SdIo.h"
#include "v3f/SdSpill.h"

namespace {

constexpr uint32_t kBlk = CFG_SPILL_CHUNK / 512u, kAll = 176u;
static_assert(kAll * kBlk <= CFG_SPILL_SECTORS, "inside the line's part");
enum : uint8_t { kErase = 1u, kAgain = 2u, kBack = 4u, kRead = 8u, kSlow = 16u };
struct Way {
    uint8_t n, how;
};
PA_COLD_DATA const Way kWay[] = {{1u, 0u}, {2u, 0u}, {4u, 0u}, {4u, kErase}, {1u, kAgain}, {1u, kBack}, {1u, kRead}, {1u, kSlow}};   /* numbered 0 to 7 in the answer */
static_assert(sizeof(kWay) / sizeof(kWay[0]) == SdTestRes::kWays, "one result each");

SdTestRes s_r;
bool      s_on, s_wait, s_sent, s_reading;
uint8_t   s_w;
uint32_t  s_i, s_t0, s_out, s_all, s_after;   /* commands of this way; start of this one; its last block out; us of this way */

PA_COLD void wayEnd(uint32_t state)
{
    s_r.errors = (uint16_t)(SdCard::errors() - s_r.errors);
    s_r.state  = (uint16_t)state;
    s_on       = false;
}

PA_COLD void wayDone(bool ok)
{
    const Way &w = kWay[s_w];
    s_wait = false;
    if (!ok) {
        wayEnd(4u);
        return;
    }
    if (s_reading) {
        s_reading = false;
        return;
    }
    const uint32_t now = micros(), took = now - s_t0;
    auto          &r   = s_r.r[s_w];
    s_all += took;
    s_after += s_sent ? now - s_out : 0u;
    r.cmds   = (uint16_t)(r.cmds + 1u);
    r.all    = (uint16_t)(s_all / 1000u);
    r.after  = (uint16_t)(s_after / 1000u);
    r.worst  = took / 1000u > r.worst ? (uint16_t)(took / 1000u) : r.worst;
    r.paused = (uint16_t)(r.paused + (took > w.n * CFG_SPILL_PAUSE_US ? 1u : 0u));
    s_reading = (w.how & kRead) != 0u;
    if (++s_i * w.n >= kAll) {
        s_i = s_all = s_after = 0u;
        s_reading = false;
        if (++s_w == SdTestRes::kWays) {
            wayEnd(2u);
        }
    }
}

PA_COLD void wayNext()
{
    if (!SdSpill::ringMine() || SdCard::state() != SdCard::State::Ready || SdIo::xfer()) {
        return;   /* the stream gives the ring back first */
    }
    if (SdSpill::lba() == 0u) {
        wayEnd(3u);
        return;
    }
    const Way &w = kWay[s_w];
    if ((w.how & kSlow) != 0u && micros() - s_t0 < 20000u) {
        return;
    }
    bool ok;
    (void)SdCard::readDone(ok);
    const uint32_t at = (w.how & kAgain) != 0u ? s_i % 4u : (w.how & kBack) != 0u ? s_i ^ 3u : s_i * w.n;
    uint8_t *const b  = Play::ring();
    s_sent = false;
    s_wait = s_reading ? SdCard::read(SdSpill::lba() + (at + kAll / 2u) % kAll * kBlk, (uint16_t)kBlk, b)
                       : SdCard::write(SdSpill::lba() + at * kBlk, (uint16_t)(w.n * kBlk), b, true, (w.how & kErase) != 0u);
    s_t0 = micros();
}

PA_COLD void wayStep()
{
    if (!s_wait) {
        wayNext();
        return;
    }
    bool ok;
    if (SdCard::readDone(ok)) {
        wayDone(ok);
    } else if (!s_sent && !s_reading && SdCard::written() == kWay[s_w].n * kBlk) {
        s_sent = true;
        s_out  = micros();
    }
}

}  // namespace

namespace SdTest {

PA_COLD bool start()
{
    g_mailbox.disp.sd_test = (uint32_t)(uintptr_t)&s_r;
    if (Play::active() || s_on || SdIo::busy() || SdSpill::used()) {
        return false;
    }
    s_r        = {};
    s_r.mhz    = SdCard::mhz();
    s_r.errors = (uint16_t)SdCard::errors();
    s_r.state  = 1u;
    s_i = s_w = s_all = s_after = 0u;
    s_wait = s_reading = false;
    s_on = true;
    return true;
}

void task()
{
    if (s_on) {
        wayStep();
    }
}

bool running() { return s_on; }

}  // namespace SdTest

#endif  /* CH32H417 && Core_V3F */
