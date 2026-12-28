#include "board/ZeroAll.h"

#include "board/Cal.h"
#include "board/ChargePump.h"
#include "board/OutCurrent.h"
#include "board/Relay.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

namespace {

constexpr uint8_t kNone = 0xFFu;
uint8_t  s_r = kNone;      /* the range measured now, 2 HIGH first */
uint32_t s_ms;
int64_t  s_sum;
uint32_t s_n;
bool     s_ok[3];
int32_t  s_na[3], s_span[3];
int32_t  s_blk, s_lo, s_hi;   /* 10 ms means */
uint8_t  s_blkN;
uint32_t s_ua;             /* the current at the press */

PA_COLD void enter(uint8_t r)
{
    static const ChargePump::Range kR[3] = {ChargePump::Range::Low, ChargePump::Range::Mid, ChargePump::Range::High};
    s_r   = r;
    s_sum = 0;
    s_n   = 0u;
    s_blk = 0;
    s_blkN = 0u;
    s_lo  = INT32_MAX;
    s_hi  = INT32_MIN;
    s_ms  = millis();
    ChargePump::lend(kR[r]);
}

PA_COLD void end()
{
    int32_t ref, own[3];
    s_r = kNone;
    if (ZeroAll::result(s_ok, s_na, s_span, ref, own)) {
        Cal::refSet(ref);
        Cal::ownSet(1u, own[1]);
        Cal::ownSet(2u, own[2]);
        Debug::printf("  zero: %ld nA, mid %+ld nA, high %+ld nA\r\n", (long)ref, (long)own[1], (long)own[2]);
    }
    ChargePump::giveBack();
}

}  // namespace

PA_COLD bool ZeroAll::result(const bool (&ok)[3], const int32_t (&na)[3], const int32_t (&span)[3], int32_t &ref, int32_t (&own)[3])
{
    static PA_COLD_DATA constexpr int32_t kOwn[3] = {0, CFG_ZALL_OWN_MID_NA, CFG_ZALL_OWN_HIGH_NA}, kStill[3] = {CFG_ZALL_STILL_LOW_NA, CFG_ZALL_STILL_MID_NA, CFG_ZALL_STILL_HIGH_NA};
    const uint8_t f = ok[0] ? 0u : ok[1] ? 1u : 2u;
    if (!ok[f]) {
        return false;
    }
    ref = na[f];
    for (uint8_t r = 0u; r < 3u; r++) {
        const int32_t d = na[r] - ref;
        /* The load moved while a range was measured, or in between: its reading says nothing about the range */
        own[r] = ok[r] && r > f && span[r] < kStill[r] && span[f] < kStill[f] && d < kOwn[r] && d > -kOwn[r] ? d : 0;
    }
    return true;
}

PA_COLD const char *ZeroAll::start()
{
    if (s_r != kNone) {
        return "zero already running";
    }
    uint32_t seq;
    s_ua = OutCurrent::ua(seq);
    if (s_ua >= (uint32_t)CFG_UZ_MAX_NA / 1000u) {
        return "over 2 A";
    }
    Cal::refClear();   /* all of it is measured anew */
    s_ok[0] = s_ok[1] = s_ok[2] = false;
    enter(2u);
    return nullptr;
}

PA_COLD void ZeroAll::cancel()
{
    if (s_r != kNone) {
        s_r = kNone;
        ChargePump::giveBack();
    }
}

bool ZeroAll::busy() { return s_r != kNone; }

void ZeroAll::see(uint8_t r, int32_t na)
{
    if (s_r == kNone || msSince(s_ms) < CFG_ZALL_SKIP_MS) {
        return;
    }
    if (r != s_r) {        /* over the end of this range */
        s_n = 0x80000000u;
        return;
    }
    s_sum += na;
    s_n++;
    s_blk += na / 10;
    if (++s_blkN == 10u) {
        s_lo   = s_blk < s_lo ? s_blk : s_lo;
        s_hi   = s_blk > s_hi ? s_blk : s_hi;
        s_blk  = 0;
        s_blkN = 0u;
    }
}

PA_COLD static void runZero()
{
    static constexpr uint16_t kMs[3]  = {CFG_ZALL_LOW_MS, CFG_ZALL_MID_MS, CFG_ZALL_HIGH_MS};
    static constexpr uint32_t kFit[2] = {CFG_ZALL_LOW_UA, CFG_ZALL_MID_UA};
    if (!Relay::k1Closed()) {
        ZeroAll::cancel();
        return;
    }
    if (msSince(s_ms) < (uint32_t)CFG_ZALL_SKIP_MS + kMs[s_r]) {
        return;
    }
    s_ok[s_r] = s_n >= kMs[s_r] / 2u && s_n < 0x80000000u;
    s_na[s_r] = s_ok[s_r] ? (int32_t)(s_sum / (int64_t)s_n) : 0;
    s_span[s_r] = s_hi > s_lo ? s_hi - s_lo : 0;
    /* the next finer one only if the current fits it, by what was just read */
    const int32_t  v = s_ok[s_r] ? s_na[s_r] : (int32_t)s_ua * 1000;
    const uint32_t u = (uint32_t)(v < 0 ? -v : v) / 1000u;
    if (s_r != 0u && u < kFit[s_r - 1u]) {
        enter((uint8_t)(s_r - 1u));
    } else {
        end();
    }
}

void ZeroAll::task()
{
    if (s_r != kNone) {
        runZero();   /* asked for by hand, under a second */
    }
}
