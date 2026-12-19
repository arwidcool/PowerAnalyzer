/*
 * board/OutputSeq.cpp - see OutputSeq.h.
 */
#include "board/OutputSeq.h"

#include "board/Cal.h"
#include "board/Ovp.h"
#include "board/Relay.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"

namespace {

OutputSeq::St s_st = OutputSeq::St::Off;
uint32_t      s_mv, s_ua, s_startMs, s_setMs;
uint16_t      s_code;
const char   *s_why;

PA_COLD void drop(const char *why)
{
    s_st = OutputSeq::St::Off;
    Relay::openK1();
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
    SourceEnable::lmr(false);
    s_why = why;
}

PA_COLD void send()
{
    Setpoints::vsetMv(s_mv);
    s_code  = Setpoints::vsetUserCode();
    s_setMs = millis();
}

PA_COLD void step()
{
    const char *why = nullptr;
    switch (s_st) {
    case OutputSeq::St::Buck:
        why = "no VPRE power good";
        if (SourceEnable::lmrGood() && Setpoints::vsetAtZero()) {
            Setpoints::isetSetUa(s_ua);
            if (const char *no = SourceEnable::cos(true)) {
                drop(no);
                return;
            }
            s_st = OutputSeq::St::Test;
        }
        break;
    case OutputSeq::St::Test:
        why = "self-test not passed";
        if (SourceEnable::cosOn() && !SelfTest::running()) {
            send();
            s_st = OutputSeq::St::Ramp;
        }
        break;
    case OutputSeq::St::Ramp:
        if (!SourceEnable::cosOn()) {
            drop("turned off by a protection");
            return;
        }
        why = Relay::closeK1();
        if (!why) {
            s_st  = OutputSeq::St::On;
            s_why = nullptr;
        }
        break;
    default:
        break;
    }
    if (why && msSince(s_startMs) > CFG_OUTSEQ_TIMEOUT_MS) {
        drop(why);
    }
}

}  // namespace

namespace OutputSeq {

void task()
{
    if (s_st == St::Off) {
        return;
    }
    if (s_st != St::On) {
        step();
    } else if (!SourceEnable::cosOn() || !Relay::k1Closed()) {
        s_st  = St::Off;   /* a protection or the console; what is still on stays as it left it */
        s_why = "turned off by a protection";
    }
}

PA_COLD const char *on()
{
    if (s_st != St::Off) {
        return nullptr;
    }
    if (s_ua == 0u) {
        return "set CURR first";
    }
    if (Relay::discharging()) {
        return "discharge on";
    }
    if (SourceEnable::cosOn() && Relay::k1Closed()) {   /* the console turned it on */
        Setpoints::isetSetUa(s_ua);
        send();
        s_st = St::On;
        return nullptr;
    }
    Relay::openK1();
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
    SourceEnable::lmr(true);
    s_why     = nullptr;
    s_startMs = millis();
    s_st      = St::Buck;
    return nullptr;
}

PA_COLD void off()
{
    const bool starting = s_st != St::Off && s_st != St::On;
    drop(starting ? "turned off" : nullptr);
}

St          state() { return s_st; }
const char *why() { return s_why; }

PA_COLD const char *setMv(uint32_t mv)
{
    if (mv != 0u && Relay::discharging()) {
        return "discharge on";
    }
    s_mv    = mv;
    s_setMs = millis();
    if (s_st == St::Ramp || s_st == St::On) {
        send();
    } else if (s_st == St::Off && SourceEnable::cosOn()) {
        /* 26.276: K1 opened by the console or the page put us Off with the LDO still on. The value was stored
         * and never sent. Send it, and take the output back once K1 is closed again. */
        send();
        if (Relay::k1Closed() && s_ua != 0u) {
            Setpoints::isetSetUa(s_ua);
            s_why = nullptr;
            s_st  = St::On;
        }
    }
    return nullptr;
}

PA_COLD const char *setUa(uint32_t ua)
{
    s_ua = ua;
    if (s_st == St::Test || s_st == St::Ramp || s_st == St::On) {
        Setpoints::isetSetUa(ua);
    }
    return nullptr;
}

PA_COLD uint32_t mv()
{
    if (s_st == St::On && Setpoints::vsetUserCode() != s_code) {   /* 'vout' on the console */
        s_code          = Setpoints::vsetUserCode();
        const int32_t t = Setpoints::outUv(s_code);
        s_mv            = Setpoints::goalMv() != 0u ? Setpoints::goalMv() : (t > 0 ? (uint32_t)t / 1000u : 0u);
    }
    return s_mv;
}

uint32_t ua() { return s_ua; }

PA_COLD void forget() { s_mv = s_ua = 0u; }

PA_COLD bool settled()
{
    if (s_st == St::Off) {
        return true;
    }
    if (s_st != St::On || Setpoints::vsetCode() != Setpoints::vsetTargetCode()) {
        return false;   /* still coming on or ramping */
    }
    uint32_t       out;
    const uint32_t tgt = Ovp::targetMv();
    return (Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && (out > tgt ? out - tgt : tgt - out) <= CFG_OUTSEQ_SETTLE_MV) ||
           msSince(s_setMs) > CFG_OUTSEQ_SETTLE_MS;   /* the current limit holds it back */
}

}  // namespace OutputSeq
