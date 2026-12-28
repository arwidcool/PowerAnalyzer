/*
 * board/ZeroSweep.cpp - see ZeroSweep.h.
 */
#include "board/ZeroSweep.h"

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/CapModel.h"
#include "board/ChargePump.h"
#include "board/OutputSeq.h"
#include "board/Relay.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board/ZeroLine.h"
#include "board_config.h"
#include "board_faults.h"
#include "net/FwUpdate.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

namespace {

enum class St : uint8_t { Wait, Buck, Test, Stop, Wide, Fine, Down, Idle };   /* Wide: at a stop, in MID, then in HIGH */

/* up and down mixed: a leftover of the capacitor has both signs and does not look like a slope */
PA_COLD_DATA const uint16_t kMv[] = CFG_ZSWEEP_MV;
constexpr uint8_t           kN    = sizeof(kMv) / sizeof(kMv[0]);
static_assert(kN <= CFG_ZSWEEP_N, "more stops than ZeroLine keeps");
PA_COLD_DATA const int8_t kDev[] = CFG_ZSWEEP_DEV_NA;
static_assert(sizeof(kDev) == kN, "one per stop");

St              s_st = St::Wait;
bool            s_wantRef;          /* the first auto-zero pass of this boot is in */
bool            s_line;             /* a line of this start is in use */
uint8_t         s_k;
uint8_t         s_pass;             /* 0: warms the capacitor up, 1: counts */
uint8_t         s_lines;            /* lines of this start in the mean */
uint32_t        s_ms;               /* start of this state or stop */
uint32_t        s_moveMs;           /* start of the way to a stop */
uint32_t        s_endMs;            /* the last sweep's end */
uint8_t         s_early;            /* sweeps done since the start, up to 2: the capacitor's past before the start is not known */
int64_t         s_na, s_uv;
uint32_t        s_n;
ZeroLine::Stops s_stops;
const char     *s_why = "not run";
uint8_t         s_r;                /* Wide: 1 MID, 2 HIGH */
int32_t         s_wide[3];          /* mean of the stops so far, nA */
uint8_t         s_wideN;
int32_t         s_last[3];          /* the last correction, for the console */
uint8_t         s_fk;               /* Fine: the step, 0 waits below the first one */
int32_t         s_fine[2][CFG_ZFINE_N];
int64_t         s_fuv;
int32_t         s_fOff;             /* OUT+ less the set voltage, uV, sum */
uint32_t        s_count;

PA_COLD void off()
{
    ChargePump::giveBack();
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
    SourceEnable::lmr(false);
}

PA_COLD void end(const char *why)
{
    off();
    s_st    = St::Idle;
    s_endMs = millis();
    s_why   = why;
    Debug::printf("  zero sweep: %s\r\n", why != nullptr ? why : "done");
}

PA_COLD void next()
{
    s_na = s_uv = 0;
    s_n  = 0u;
    s_ms = s_moveMs = millis();
    Setpoints::vsetGentle(kMv[s_k]);
    s_st = St::Stop;
}

/* the first stops after a start are short: a line at about 10 s instead of none */
bool quick() { return s_early == 0u && s_pass == 0u && s_k < CFG_ZSWEEP_QUICK_N; }

PA_COLD void stopNext();
PA_COLD void fineGo();

PA_COLD void stopDone()
{
    if (s_n < (quick() ? CFG_ZSWEEP_QUICK_STEPS : CFG_ZSWEEP_MIN_STEPS)) {
        end("no reading");
        return;
    }
    const uint32_t mv = (uint32_t)(s_uv / (int64_t)s_n) / 1000u;
    ZeroLine::add(s_stops, mv, (int32_t)(s_na / (int64_t)s_n) + Cal::zeroLineNa(mv) - kDev[s_k]);
    if (s_pass == 1u && s_k < CFG_ZSWEEP_WIDE_N) {
        s_r  = 1u;
        s_na = 0;
        s_n  = 0u;
        s_ms = millis();
        s_st = St::Wide;
        ChargePump::lend(ChargePump::Range::Mid);
        return;
    }
    stopNext();
}

/* MID and HIGH at this stop: 'na' is what their zero still misses */
PA_COLD void wideDone()
{
    if (s_n < CFG_ZSWEEP_WIDE_MIN_N) {
        end("no reading");
        return;
    }
    s_wide[s_r] += (int32_t)(s_na / (int64_t)s_n) / (int32_t)CFG_ZSWEEP_WIDE_N;
    s_na = 0;
    s_n  = 0u;
    s_ms = millis();
    if (s_r == 1u) {
        s_r = 2u;
        ChargePump::lend(ChargePump::Range::High);
        return;
    }
    ChargePump::lend(ChargePump::Range::Auto);
    if (++s_wideN == CFG_ZSWEEP_WIDE_N) {
        for (uint8_t r = 1u; r < 3u; r++) {
            const int32_t most = r == 1u ? CFG_ZSWEEP_WIDE_MID_NA : CFG_ZSWEEP_WIDE_HIGH_NA;
            s_last[r]          = s_wide[r] > most ? most : s_wide[r] < -most ? -most : s_wide[r];
            Cal::zeroWide(r, s_last[r]);
        }
    }
    stopNext();
}

PA_COLD void stopNext()
{
    ZeroLine::Line l;
    if (++s_k < kN) {
        if (s_k == CFG_ZSWEEP_QUICK_N && s_pass == 0u && !s_line && ZeroLine::fit(s_stops, l, true)) {
            Cal::zeroLineSet(l, 1u);
            s_line = true;
        }
        next();
        return;
    }
    const bool     ok = ZeroLine::fit(s_stops, l);
    if (s_pass == 0u) {
        if (ok && s_early == 0u) {
            Cal::zeroLineSet(l, 1u);   /* better than the quick one until the second pass ends */
            s_line = true;
        }
        s_pass    = 1u;
        s_wide[1] = s_wide[2] = 0;
        s_wideN   = 0u;
        s_k       = 0u;
        s_stops.n = 0u;
        next();
        return;
    }
    if (ok) {
        s_lines = s_early == 0u ? 0u : s_lines;   /* the first sweep after a start does not know the capacitor's past */
        s_lines += s_early != 0u && s_lines < CFG_ZSWEEP_MEAN_N ? 1u : 0u;
        Cal::zeroLineSet(l, s_lines > 1u ? s_lines : 1u);
        s_line = true;
        s_early += s_early < 2u ? 1u : 0u;
    }
    s_why  = ok ? nullptr : "no line";
    s_r    = 1u;
    s_fk   = 0u;
    s_fOff = 0;
    fineGo();
    ChargePump::lend(ChargePump::Range::Mid);
}

/* up from below, as an output that comes on does: between 3.288 and 3.294 V the amplifier keeps the side it is on */
PA_COLD void fineGo()
{
    s_st     = St::Fine;
    s_na     = 0;
    s_fuv    = 0;
    s_n      = 0u;
    s_moveMs = s_ms = millis();
    Setpoints::vsetGentle(s_fk == 0u ? CFG_ZFINE_MV - 20u : CFG_ZFINE_MV + (s_fk - 1u) * CFG_ZFINE_STEP_MV);
}

PA_COLD void fineDone()
{
    if (s_fk != 0u) {
        if (s_n < CFG_ZFINE_MIN_N) {
            end("no reading");
            return;
        }
        s_fine[s_r - 1u][s_fk - 1u] = (int32_t)(s_na / (int64_t)s_n);
        s_fOff += (int32_t)(s_fuv / (int64_t)s_n);
    }
    if (s_fk < CFG_ZFINE_N) {
        s_fk++;
        fineGo();
        return;
    }
    if (s_r == 1u) {
        s_r  = 2u;
        s_fk = 0u;
        fineGo();
        ChargePump::lend(ChargePump::Range::High);
        return;
    }
    Cal::zeroFine(s_fine[0], s_fine[1], s_fOff / (int32_t)(2u * CFG_ZFINE_N));
    ChargePump::lend(ChargePump::Range::Auto);
    s_count += s_why == nullptr ? 1u : 0u;
    s_moveMs = millis();
    s_st     = St::Down;   /* down in LOW too, then off */
    Setpoints::vsetGentle(0u);
}

PA_COLD void start()
{
    ChargePump::lend(ChargePump::Range::Auto);   /* LOW reads, also with a range fixed */
    Setpoints::isetSetUa(CFG_ZSWEEP_ISET_UA);
    SourceEnable::lmr(true);
    s_stops.n = 0u;
    s_k       = 0u;
    s_pass    = 0u;
    s_ms      = millis();
    s_st      = St::Buck;
}

PA_COLD void buck()
{
    if (SourceEnable::lmrGood() && Setpoints::vsetAtZero()) {
        if (const char *no = SourceEnable::cos(true)) {
            end(no);
            return;
        }
        s_st = St::Test;
    }
}

uint32_t againMs()
{
    return s_early == 0u || s_early > 1u ? (uint32_t)CFG_ZSWEEP_AGAIN_MS : (uint32_t)CFG_ZSWEEP_SECOND_MS;
}

bool quiet()
{
    return !FwUpdate::busy() && OutputSeq::state() == OutputSeq::St::Off && !SourceEnable::cosOn() && !SourceEnable::lmrOn() && !Relay::k1Closed() &&
           !Relay::discharging();
}

}  // namespace

namespace ZeroSweep {

bool running() { return s_st == St::Buck || s_st == St::Test || s_st == St::Stop || s_st == St::Wide || s_st == St::Fine || s_st == St::Down; }
uint32_t    count() { return s_count; }
const char *why() { return s_why; }

PA_COLD uint8_t percent()
{
    if (!running()) {
        return 0u;
    }
    if (s_st == St::Fine) {
        return (uint8_t)(82u + (s_r == 1u ? s_fk / 4u : 6u + s_fk * 12u / (CFG_ZFINE_N + 1u)));
    }
    return s_st == St::Down ? 100u : (uint8_t)((s_pass * kN + s_k) * 82u / (2u * kN));
}

bool away() { return !Relay::k1Closed() && (running() || OutputSeq::state() == OutputSeq::St::Down || OutputSeq::charging()); }

/* The sweep itself: output off, some seconds after a start and now and then */
PA_COLD static void walk()
{
    if (Relay::k1Closed()) {   /* the console: the LDO is the output's now */
        ChargePump::giveBack();
        s_st = St::Wait;
        return;
    }
    if (s_st == St::Stop) {
        if (!SourceEnable::cosOn()) {
            end("turned off by a protection");
        } else if (Setpoints::vsetMoving()) {
            s_ms = millis();   /* the stop begins when it is there */
            if (msSince(s_moveMs) > CFG_ZSWEEP_MOVE_MS) {
                end("the voltage does not move");
            }
        } else if (msSince(s_ms) >= (quick() ? CFG_ZSWEEP_QUICK_MS : CFG_ZSWEEP_STOP_MS)) {
            stopDone();
        }
        return;
    }
    if (s_st == St::Fine) {
        if (!SourceEnable::cosOn()) {
            end("turned off by a protection");
        } else if (Setpoints::vsetMoving()) {
            s_ms = millis();
            if (msSince(s_moveMs) > CFG_ZSWEEP_MOVE_MS) {
                end("the voltage does not move");
            }
        } else if (msSince(s_ms) >= (s_fk == 0u ? 500u : s_r == 1u ? CFG_ZFINE_MID_MS : CFG_ZFINE_HIGH_MS)) {
            fineDone();
        }
        return;
    }
    if (s_st == St::Wide) {
        if (!SourceEnable::cosOn()) {
            end("turned off by a protection");
        } else if (msSince(s_ms) >= (s_r == 1u ? CFG_ZSWEEP_MID_MS : CFG_ZSWEEP_HIGH_MS)) {
            wideDone();
        }
        return;
    }
    if (s_st == St::Down) {
        if (Setpoints::vsetAtZero() || !SourceEnable::cosOn() || msSince(s_moveMs) > CFG_ZSWEEP_MOVE_MS) {
            end(s_why);
        }
        return;
    }
    if (s_st == St::Buck) {
        buck();
    } else if (SourceEnable::cosOn() && !SelfTest::running()) {
        next();
    }
    if (s_st != St::Stop && s_st != St::Wide && s_st != St::Fine && s_st != St::Idle && msSince(s_ms) > CFG_OUTSEQ_TIMEOUT_MS) {
        end("source not up");
    }
}

void task()
{
    if (s_st == St::Idle) {
        if (msSince(s_endMs) > againMs()) {   /* it drifts with the board: again at the next output off */
            s_ms = millis();
            s_st = St::Wait;
        }
        return;
    }
    if (s_st == St::Wait) {
        /* The line keeps the auto-zero it was taken with, so LOW's may settle later: only the first pass is waited for. */
        s_wantRef = s_wantRef || Cal::zeroFirst();
        /* After a watchdog trip or restart the LDO does not come on by itself: not until the user clears the fault */
        if (!quiet() || Cal::zeroAsked() || Cal::capNf() == nullptr || Fault::isLive(FAULT_WATCHDOG)) {
            s_ms = millis();
        } else if (!Acq::running()) {
            s_ms = millis();
            if (!Acq::owns()) {
                (void)Acq::start();
            }
        } else if (s_wantRef && msSince(s_ms) > CFG_ZSWEEP_QUIET_MS) {
            start();
        }
        return;
    }
    walk();
}

void see(int32_t na, uint32_t uv)
{
    if (s_st == St::Stop && msSince(s_ms) >= CFG_ZSWEEP_SKIP_MS) {
        s_na += na;
        s_uv += uv;
        s_n++;
    }
}

void seeWide(uint8_t r, int32_t na, uint32_t uv)
{
    if (s_st == St::Fine) {
        if (s_fk != 0u && r == s_r && msSince(s_ms) >= CFG_ZFINE_SKIP_MS) {
            s_na += na;
            s_fuv += (int32_t)uv - (int32_t)((CFG_ZFINE_MV + (s_fk - 1u) * CFG_ZFINE_STEP_MV) * 1000u);
            s_n++;
        }
        return;
    }
    if (s_st == St::Wide && r == s_r && msSince(s_ms) >= CFG_ZSWEEP_WIDE_SKIP_MS) {
        s_na += na;
        s_n++;
    }
}

PA_COLD void request()
{
    if (s_st == St::Idle) {
        s_ms = millis();
        s_st = St::Wait;
    }
}

PA_COLD void stop()
{
    ChargePump::giveBack();
    if (running()) {
        s_st = St::Wait;   /* the caller takes the LDO down and up again itself */
    }
}

PA_COLD void yield()
{
    if (running()) {
        off();
        s_ms = millis();
        s_st = St::Wait;
    }
}

PA_COLD void show()
{
    static PA_COLD_DATA const char *const kSt[] = {"waiting", "running", "running", "running", "running", "running", "running", "idle"};
    Debug::printf("  mid %ld nA, high %ld nA by the last sweep\r\n", (long)s_last[1], (long)s_last[2]);
    Debug::printf("  zero sweep %s, last: %s, stops", kSt[(uint8_t)s_st], s_why != nullptr ? s_why : "done");
    for (uint16_t i = 0u; i < s_stops.n; i++) {
        Debug::printf(" %u:%ld", (unsigned)s_stops.mv[i], (long)s_stops.na[i]);
    }
    Debug::print("\r\n");
}

namespace {
PA_COLD void cmdZs(uint8_t, char **)
{
    request();
    show();
}
}  // namespace

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"zsweep", "zsweep: zero of LOW over the voltage range, relay open", cmdZs},
};
const uint8_t kCmdCount = sizeof(cmds) / sizeof(cmds[0]);

}  // namespace ZeroSweep
