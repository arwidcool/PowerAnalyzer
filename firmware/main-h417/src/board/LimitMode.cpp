/*
 * board/LimitMode.cpp - see LimitMode.h.
 */
#include "board/LimitMode.h"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"
#include "system/Debug.h"
#include "system/Fault.h"

namespace {

LimitLogic::Set   s_set = {LimitLogic::Hold, CFG_LIMOFF_MS};
LimitLogic::Watch s_w;

/* false: no OUT+ reading, nothing can be said. A dead OUT+ reading turns the output off by itself (Ovp). */
bool look(LimitLogic::In &i, uint32_t ma)
{
    uint32_t mv;
    if (!Ovp::outMv(mv, CFG_RAMP_OUT_MAX_MS)) {
        return false;
    }
    i = {Setpoints::inCc(mv), ma, Setpoints::limitMa(), Setpoints::setLimitMa(), mv, Ovp::targetMv()};
    return true;
}

bool on() { return SourceEnable::cosOn() && Relay::k1Closed(); }

PA_COLD void offSay(uint32_t ma)
{
    Fault::raise(FAULT_LIMIT_OFF, (uint16_t)(ma > 65535u ? 65535u : ma), faultRuntimeSeverity(FAULT_LIMIT_OFF));
    Debug::printf("\r\n  OFF AT THE LIMIT: %lu mA for %u ms. K1 open, EN_COS low, VSET 0\r\n", (unsigned long)ma, (unsigned)s_set.ms);
}

}  // namespace

namespace LimitMode {

void sample(uint32_t dtUs, uint32_t ma)
{
    if (s_set.mode == LimitLogic::Hold) {
        return;
    }
    if (!on()) {
        s_w.reset();
        return;
    }
    LimitLogic::In i;
    if (!look(i, ma) || !s_w.sample(dtUs, s_set, i)) {
        return;
    }
    Relay::openK1();
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
    Acq::keepTrip();
    s_w.reset();
    offSay(ma);
}

uint32_t cap(uint32_t ma)
{
    const uint32_t c = s_w.capMa();
    return c < ma ? c : ma;
}

bool            watches() { return s_set.mode != LimitLogic::Hold; }
bool            folded() { return s_w.folded(); }
LimitLogic::Set get() { return s_set; }

PA_COLD void set(LimitLogic::Set s)
{
    s.ms = (uint16_t)LimitLogic::nearMs(s.ms);
    if (s.mode != s_set.mode) {
        s_w.reset();
    }
    s_set = s;
}

PA_COLD State state()
{
    LimitLogic::In i;
    uint32_t       ma;
    if (!on()) {
        return Fault::isLive(FAULT_LIMIT_OFF) ? State::Tripped : State::None;
    }
    if (folded()) {
        return State::Folded;
    }
    return OutCurrent::ma(ma, CFG_LIVE_MAX_AGE_MS) && look(i, ma) && LimitLogic::atLimit(i) ? State::AtLimit : State::None;
}

PA_COLD void cmd(uint8_t argc, char **argv)
{
    static PA_COLD_DATA const char *const kName[] = {"hold", "fold", "off"};
    static PA_COLD_DATA const char *const kState[] = {"not at the limit", "at the limit", "FOLDED BACK", "turned off at the limit"};
    if (argc >= 2) {
        LimitLogic::Set s = s_set;
        uint8_t         m = 0u;
        while (m < LimitLogic::kModes && strcmp(argv[1], kName[m]) != 0) {
            m++;
        }
        char               *end = nullptr;
        const unsigned long ms  = argc >= 3 ? strtoul(argv[2], &end, 10) : s.ms;
        if (m >= LimitLogic::kModes || (end != nullptr && *end != '\0') || ms < CFG_LIMOFF_MIN_MS || ms > CFG_LIMOFF_MAX_MS) {
            Debug::printf("  usage: atlimit <hold|fold|off> [%u..%u ms]\r\n", (unsigned)CFG_LIMOFF_MIN_MS, (unsigned)CFG_LIMOFF_MAX_MS);
            return;
        }
        s.mode = (LimitLogic::Mode)m;
        s.ms   = (uint16_t)ms;
        set(s);
    }
    Debug::printf("  at the limit: %s, off after %u ms, %s, limit %lu of %lu mA\r\n", kName[s_set.mode], (unsigned)s_set.ms,
                  kState[(uint8_t)state()], (unsigned long)Setpoints::limitMa(), (unsigned long)Setpoints::setLimitMa());
}

}  // namespace LimitMode
