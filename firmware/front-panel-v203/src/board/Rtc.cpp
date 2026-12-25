#include "board/Rtc.h"

#include <stdlib.h>

#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"

namespace {

enum class St : uint8_t { Off, WaitLse, Sync, Config, Run, NoLse, WrongClock };

St                s_st;
uint32_t          s_startMs;
uint32_t          s_lseMs;   /* LSE start time, for the report */
volatile bool     s_setPending;
volatile uint32_t s_setVal;
uint32_t          s_sets;
uint32_t          s_lastCnt, s_lastCntMs;   /* the count moved then: it must every second */

PA_COLD_DATA const char *const kSt[] = {"off", "LSE starting", "syncing", "configuring", "running", "no LSE",
                                         "RTC on another clock (needs a backup reset, not done)"};

constexpr uint32_t kSelMask = 3u << 8;

void run()
{
    s_lastCnt   = Rtc::epoch();
    s_lastCntMs = millis();
    s_st        = St::Run;
}

/* The clock stood still: whatever the count says is not the time. It must be set again. */
void stopped()
{
    BKP->DATAR2 = 0u;
    s_st        = St::NoLse;
    Debug::line("RTC  ", "LSE stopped, time not valid");
}

bool rtoff() { return (RTC->CTLRL & RTC_CTLRL_RTOFF) != 0u; }

}  // namespace

/* Backup access is open from rung `pins safe` (PWR DBP). */
PA_COLD Ladder::Status Rtc::begin()
{
    const uint32_t bd = RCC->BDCTLR;
    s_startMs         = millis();
    if ((bd & RCC_RTCEN) && (bd & kSelMask) == RCC_RTCSEL_LSE) {
        RTC->CTLRL &= (uint16_t)~RTC_CTLRL_RSF;   /* already running from the cell: wait for the register sync */
        s_st = St::Sync;
        return Ladder::WAIT;   /* some 30 us: the link must not answer "time not set" in between */
    } else if ((bd & kSelMask) != 0u && (bd & kSelMask) != RCC_RTCSEL_LSE) {
        s_st = St::WrongClock;
    } else {
        RCC->BDCTLR |= RCC_LSEON;
        s_st = St::WaitLse;
    }
    return Ladder::OK;
}

void Rtc::task()
{
    switch (s_st) {
        case St::WaitLse:
            if (RCC->BDCTLR & RCC_LSERDY) {
                s_lseMs = msSince(s_startMs);
                RCC->BDCTLR |= RCC_RTCSEL_LSE | RCC_RTCEN;
                RTC->CTLRL &= (uint16_t)~RTC_CTLRL_RSF;
                s_startMs = millis();
                s_st      = St::Config;
            } else if (msSince(s_startMs) >= CFG_RTC_LSE_MS) {
                s_st = St::NoLse;
            }
            break;
        case St::Config:   /* fresh RTC: 1 s prescaler, count from 0 */
            if (rtoff() && (RTC->CTLRL & RTC_CTLRL_RSF)) {
                RTC->CTLRL |= RTC_CTLRL_CNF;
                RTC->PSCRH = (uint16_t)(CFG_RTC_PRESCALE >> 16);
                RTC->PSCRL = (uint16_t)(CFG_RTC_PRESCALE & 0xFFFFu);
                RTC->CTLRL &= (uint16_t)~RTC_CTLRL_CNF;
                BKP->DATAR2 = 0u;
                run();
            } else if (msSince(s_startMs) >= CFG_RTC_SYNC_MS) {
                stopped();
            }
            break;
        case St::Sync:
            if ((RCC->BDCTLR & RCC_LSERDY) && (RTC->CTLRL & RTC_CTLRL_RSF)) {
                run();
            } else if (msSince(s_startMs) >= CFG_RTC_SYNC_MS) {
                stopped();
            }
            break;
        case St::Run: {
            const uint32_t e = epoch();
            if (e != s_lastCnt) {
                s_lastCnt   = e;
                s_lastCntMs = millis();
            } else if (msSince(s_lastCntMs) >= CFG_RTC_STOP_MS) {
                stopped();
                break;
            }
            if (s_setPending && rtoff()) {
                const uint32_t v = s_setVal;
                RTC->CTLRL |= RTC_CTLRL_CNF;
                RTC->CNTH = (uint16_t)(v >> 16);
                RTC->CNTL = (uint16_t)(v & 0xFFFFu);
                RTC->CTLRL &= (uint16_t)~RTC_CTLRL_CNF;
                BKP->DATAR2   = CFG_BKP_RTC_VALID;
                s_setPending  = false;
                s_sets++;
            }
            break;
        }
        default: break;
    }
}

PA_COLD Ladder::Status Rtc::verify(char *detail, size_t n)
{
    if (s_st == St::Sync) {
        task();
        if (s_st == St::Sync) {
            Fmt::format(detail, n, "waiting for the register sync");
            return Ladder::WAIT;
        }
    }
    if (s_st == St::NoLse || s_st == St::WrongClock) {
        Fmt::format(detail, n, "%s", kSt[(uint8_t)s_st]);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "LSE, %s, time %s", kSt[(uint8_t)s_st], valid() ? "valid" : "not set");
    return Ladder::OK;
}

bool Rtc::running() { return s_st == St::Run; }
bool Rtc::valid() { return s_st == St::Run && BKP->DATAR2 == CFG_BKP_RTC_VALID; }

uint32_t Rtc::epoch()   /* high, low, high again: a carry between the two reads is caught */
{
    uint16_t h = RTC->CNTH, l = RTC->CNTL;
    const uint16_t h2 = RTC->CNTH;
    if (h2 != h) {
        h = h2;
        l = RTC->CNTL;
    }
    return ((uint32_t)h << 16) | l;
}

void Rtc::set(uint32_t e)
{
    s_setVal     = e;
    s_setPending = true;
}

PA_COLD static void cmdRtc(uint8_t argc, char **argv)
{
    if (argc >= 3u && argv[1][0] == 's') {
        Rtc::set((uint32_t)strtoul(argv[2], nullptr, 10));
        Debug::printf("  queued\r\n");
        return;
    }
    Debug::printf("  %s  epoch %lu  %s  LSE start %lu ms  sets %lu  BDCTLR 0x%04lx\r\n", kSt[(uint8_t)s_st],
                  (unsigned long)Rtc::epoch(), Rtc::valid() ? "valid" : "not set", (unsigned long)s_lseMs,
                  (unsigned long)s_sets, (unsigned long)RCC->BDCTLR);
}

PA_COLD_DATA const Console::Cmd Rtc::cmds[] = {
    {"rtc", "RTC: state and Unix time; rtc set <epoch>", cmdRtc},
};
const uint8_t Rtc::kCmdCount = sizeof(Rtc::cmds) / sizeof(Rtc::cmds[0]);
