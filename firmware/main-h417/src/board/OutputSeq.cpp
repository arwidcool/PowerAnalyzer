/*
 * board/OutputSeq.cpp - see OutputSeq.h.
 */
#include "board/OutputSeq.h"
#include "board/ChargePump.h"

#include "board/Cal.h"
#include "board/Ovp.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board/SourceMode.h"
#include "board/ZeroAll.h"
#include "board/ZeroSweep.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#if defined(Core_V5F)
#include "system/Debug.h"
#endif

namespace {

OutputSeq::St s_st = OutputSeq::St::Off;
uint32_t s_postsMs;
uint32_t s_postsWas = UINT32_MAX;   /* the reading of the posts before this one */
uint32_t      s_mv, s_ua, s_startMs, s_setMs, s_k1Ms, s_meetMs, s_preMv;
uint32_t      s_pullMs;   /* K1 was told to close */
bool          s_up;       /* our own capacitor charges: from where the setpoint leaves until OUT+ is there */
uint32_t      s_upMs, s_farMs;
bool          s_buckOn;   /* EN_LMR went high in this start: once only, a protection that cuts it ends the start */
bool          s_chargeFirst;   /* setting: OUT+ up before K1 closes */
bool          s_charging;  /* ... in this start */
uint32_t      s_dipUs;   /* micros() when the posts took OUT+ down, 0 = they did not */
bool          s_lent;    /* HIGH borrowed before K1 closes: every current reads, and it does not change while a capacitor charges */
uint32_t      s_lentMs;
uint32_t      s_holdMs;  /* the limit at 0 since then */
bool          s_high;    /* a charge on the posts runs back into the board, 9 mA. MID reads 1.25 mA that way, LOW 12.5 uA */
uint32_t      s_wasMv;   /* OUT+ as K1 closed */
uint32_t      s_liftMv;  /* the charge found on the posts */
bool          s_lift;  /* the setpoint went up to the charge found on the posts */
bool          s_pre;   /* K1 closes first, at the voltage already on the posts */
uint16_t      s_code;
const char   *s_why;
uint32_t      s_maxMv = CFG_VOUT_MAX_MV, s_maxUa = CFG_ISET_MAX_MA * 1000u;
OutputSeq::Rel s_rel = OutputSeq::Rel::Auto;

/* What the output comes on with: the set voltage and limit, or those of a waiting sequence's first step. Never the old set
 * voltage before a sequence: 12 V set, a 1 V step first, gave the load 11.9 V for half a second [V] 26.543. */
struct Start {
    uint32_t mv, ua;
};
PA_COLD Start start()
{
    Start s = {s_mv, s_ua};
    (void)SourceMode::startAt(s.mv, s.ua);
    return s;
}

PA_COLD const char *overLimit()
{
    const Start s = start();
    return s.mv > s_maxMv ? "set voltage over the ceiling" : s.ua > s_maxUa ? "current limit over the ceiling" : nullptr;
}

void rangeBack()
{
    s_high = false;
    if (s_lent) {
        s_lent = false;
        ChargePump::giveBack();
    }
}

PA_COLD void drop(const char *why)
{
    const OutputSeq::St was = s_st;
    s_st = OutputSeq::St::Off;
    Ovp::contact(false);
    rangeBack();
    Setpoints::isetStart(false);
    Relay::openK1();
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
    SourceEnable::lmr(false);
    RangeCmp::startHold(false);
    s_why = why;
#if defined(Core_V5F)
    if (why != nullptr) {
        Debug::printf("\r\n  output off: %s, state %u, %lu ms after the start\r\n", why, (unsigned)was, (unsigned long)msSince(s_startMs));
    }
#else
    (void)was;
#endif
}

PA_COLD void send()
{
    s_mv = start().mv;   /* mv() is what the output has; after a sequence SourceMode puts the user's back */
    Ovp::contact(false);
    Setpoints::vsetMv(s_mv);
    s_code  = Setpoints::vsetUserCode();
    s_setMs = millis();
}

/* K1 closed at the posts' own voltage, the ramp only after that. Closed near the set voltage, the load's empty input
 * capacitor pulled OUT+ from 3.30 to 3.16 V and the loop threw it to 3.62 V [V] 26.544. Posts over the set voltage: as
 * before, and closeK1() refuses. */
PA_COLD void meet()
{
    s_st    = OutputSeq::St::Ramp;
    s_pre   = true;
    s_lift  = false;
    s_charging = false;
    s_dipUs  = 0u;
    s_meetMs = millis();
    s_preMv = UINT32_MAX;
    s_postsWas = UINT32_MAX;
    SelfTest::postsForget();   /* the self-test's own reading had OUT+ tied to them */
}

void lift()
{
    s_up   = true;
    s_upMs = s_farMs = millis();
}

PA_COLD const char *preStep()
{
    uint32_t out;
    if (Relay::k1Closed()) {
        /* An empty capacitor takes OUT+ down for good, a load only until the loop answers. The loop would push the whole limit
         * into it and run over: little current until the setpoint is down at OUT+, then the ramp from there. */
        if (s_charging && !s_lift && Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS)) {
            if (out + CFG_OUTSEQ_DIP_MV >= s_preMv) {
                s_dipUs = 0u;
            } else if (s_dipUs == 0u) {
                s_dipUs = micros() | 1u;
            } else if ((uint32_t)(micros() - s_dipUs) >= CFG_OUTSEQ_DIP_US) {
                Setpoints::isetSetUa(start().ua < CFG_OUTSEQ_DIP_UA ? start().ua : CFG_OUTSEQ_DIP_UA, true, true);   /* at once: no ramp */
                Setpoints::vsetJump(out);
                s_lift = true;
                s_k1Ms = millis();
                return nullptr;
            }
        }
        if (s_preMv == 0u && !s_high && Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && out >= s_wasMv + CFG_OUTSEQ_CHARGE_MV) {
            s_high = true;
            if (!s_lent) {
                s_lent = true;
                ChargePump::lend(ChargePump::Range::High);
            }
        }
        if (msSince(s_k1Ms) >= (s_lift ? CFG_OUTSEQ_LIFT_MS : CFG_OUTSEQ_CONTACT_MS)) {
            if (s_charging && !s_lift && Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && out > start().mv + CFG_OVP_MARGIN_MV) {
                drop("posts over the set voltage");
                return nullptr;
            }
            if (s_charging && s_lift) {
                Setpoints::isetSetUa(start().ua);
            }
            if (s_preMv == 0u && !s_lift && Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && (s_high || out >= CFG_OUTSEQ_LOW_MV)) {
                const uint32_t set = start().mv;
                if (out > set + CFG_OVP_MARGIN_MV) {
                    drop("posts over the set voltage");   /* a battery or a charged capacitor the sense input did not show */
                    return nullptr;
                }
                /* From 0 the ramp ran into the capacitor at full speed: +143 mV [V] 26.831. It starts at the capacitor's voltage */
                Setpoints::isetStart(false);
                Setpoints::vsetJump(out < set ? out : set);
                s_liftMv = out;
                s_lift = true;
                s_k1Ms = millis();
                return nullptr;
            }
            if (s_lent && !s_high && Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS)) {
                s_liftMv = out + CFG_OUTSEQ_FIRST_MV;   /* the current is up by then: HIGH stays, or MID once */
            }
            s_pre = false;
            Setpoints::isetStart(false);
            send();
            lift();
        }
        return nullptr;
    }
    if (s_preMv == UINT32_MAX) {
        const uint32_t posts = SelfTest::postsMv();
        if (posts == UINT32_MAX) {
            return "posts not read yet";
        }
        /* Right after the zero sweep's self-test SENSE+ still held 0.31 V of its 1 V with the posts at 0: OUT+ went there and 3 A
         * pulses ran into 1000 uF while K1 bounced [V] 26.872. Two readings in a row have to agree. A load that never does: as read */
        if (s_postsWas != UINT32_MAX && msSince(s_postsMs) < CFG_OUTSEQ_STEADY_GAP_MS) {
            SelfTest::postsForget();   /* 3 ms apart a slow fall looked steady: 0.3 V for 0.2, 0.4 A pulses */
            return "posts not steady yet";
        }
        const uint32_t was = s_postsWas;
        s_postsWas = posts;
        s_postsMs  = millis();
        if ((was == UINT32_MAX || (posts > was ? posts - was : was - posts) > CFG_OUTSEQ_STEADY_MV) && msSince(s_meetMs) < CFG_OUTSEQ_STEADY_MS) {
            SelfTest::postsForget();
            return "posts not steady yet";
        }
        const uint32_t set = start().mv;
        if (posts > set + CFG_OVP_MARGIN_MV && msSince(s_meetMs) >= CFG_OUTSEQ_DRAIN_MS) {
            s_pre = false;
            send();
            return nullptr;
        }
        if (posts > set + CFG_OUTSEQ_POSTS_MV && msSince(s_meetMs) < CFG_OUTSEQ_DRAIN_MS) {
            return "posts over the set voltage";   /* what the last run left on the load's capacitor: 1.15 V at 1 V set [V] */
        }
        s_charging = s_chargeFirst && posts < CFG_OUTSEQ_LOW_MV && set >= CFG_OUTSEQ_FIRST_MIN_MV;
        s_preMv  = s_charging ? set / 10u * 9u : posts < CFG_OUTSEQ_LOW_MV ? 0u : posts < set ? posts : set;
        if (s_preMv != 0u) {
            Setpoints::vsetMv(s_preMv);
            lift();   /* behind the relay, alone */
        }
        Setpoints::isetStart(s_preMv == 0u);   /* nothing on the posts: a short or a load finds the limit there already */
        s_holdMs = millis();
        return nullptr;
    }
    if (Setpoints::vsetCode() != Setpoints::vsetTargetCode() || !Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) ||
        (out > s_preMv ? out - s_preMv : s_preMv - out) >= (s_charging ? CFG_OUTSEQ_SETTLE_MV : CFG_OUTSEQ_LOW_MV)) {
        return "OUT+ not at the posts' voltage";
    }
    /* MID reads 1.25 mA backwards, LOW 12.5 uA: with 0.1 V left on 1000 uF there was no current for the first ms [V] 26.876 */
    if (!s_lent && ChargePump::asked() == ChargePump::Range::Auto) {
        s_lent   = true;
        s_lentMs = millis();
        ChargePump::lend(ChargePump::Range::High);
        return "range";
    }
    if (s_lent && msSince(s_lentMs) < CFG_OUTSEQ_LEND_MS) {
        return "range";
    }
    if (msSince(s_holdMs) < CFG_OUTSEQ_HOLD_MS) {
        return "range";
    }
    s_k1Ms  = millis();
    s_pullMs = s_k1Ms;
    s_wasMv = out;
    const char *no = Relay::closeK1();
    Ovp::contact(no == nullptr && (s_preMv == 0u || s_charging));
    return no;
}

PA_COLD void step()
{
    const char *why = nullptr;
    uint32_t    lim = CFG_OUTSEQ_TIMEOUT_MS, out;
    switch (s_st) {
    case OutputSeq::St::Down:   /* the zero sweep's LDO, on and tested: to 0 V, then K1 */
        why = "OUT+ not at 0";
        lim = CFG_OUTSEQ_DOWN_MS;
        if (!SourceEnable::cosOn()) {
            drop("turned off by a protection");
            return;
        }
        if (Setpoints::vsetAtZero() && Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && out < CFG_OUTSEQ_LOW_MV) {
            meet();
        }
        break;
    case OutputSeq::St::Buck:
        if (Relay::discharging()) {   /* OUTP ON right after OUTP OFF: starts when the posts are at 0 (26.557) */
            why = "discharge on";
            lim = CFG_OUTSEQ_DOWN_MS;
            break;
        }
        if (!s_buckOn) {
            /* After an over-voltage trip OUT+ holds its charge. EN_LMR with OUT+ over the limit and the LDO off reads as
             * a shorted pass transistor, tripped again, and the start ended after 5 s without a reason [V] 26.560. */
            if (Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && out + CFG_OUTSEQ_POSTS_MV > Ovp::limitMv()) {
                why = "OUT+ over the voltage protection";
                lim = CFG_OUTSEQ_DOWN_MS;
                break;
            }
            s_buckOn  = true;
            s_startMs = millis();
            RangeCmp::startHold(true);
            SourceEnable::lmr(true);
            break;
        }
        if (!SourceEnable::lmrOn()) {
            drop("turned off by a protection");
            return;
        }
        why = "no VPRE power good";
        if (SourceEnable::lmrGood() && Setpoints::vsetAtZero()) {
            if (Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && out > CFG_OVP_MARGIN_MV) {   /* the self-test refuses a charged OUT+: wait for it */
                why = "OUT+ not at 0";
                lim = CFG_OUTSEQ_DOWN_MS;
                break;
            }
            Setpoints::isetSetUa(start().ua);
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
            meet();
        }
        break;
    case OutputSeq::St::Ramp:
        if (!SourceEnable::cosOn()) {
            drop("turned off by a protection");
            return;
        }
        if (s_pre) {
            why = preStep();
            break;
        }
        why = Relay::k1Closed() ? nullptr : Relay::closeK1();
        if (!why) {
            s_st  = OutputSeq::St::On;
            s_why = nullptr;
            RangeCmp::startHold(false);
        }
        break;
    default:
        break;
    }
    if (why && msSince(s_startMs) > lim) {
        drop(why);
    }
}

}  // namespace

PA_COLD void OutputSeq::setChargeFirst(bool on) { s_chargeFirst = on; }
bool         OutputSeq::chargeFirst() { return s_chargeFirst; }
bool         OutputSeq::lifting(bool back)
{
    /* 12 to 36 mA from where the setpoint leaves to 50 mV short of it [V] 26.913. The range it needed stays up to 30 ms longer
     * and shows its noise, and so does HIGH, lent from the contact on (owner: all of it is the capacitor) [V] 26.915.
     * At the current limit OUT+ may never get there: over when the setpoint is up and stood a while. */
    if (!s_up) {
        if (!(s_pre && s_lent && s_st == St::Ramp && Relay::k1Closed() && !behindRelay())) {
            return false;
        }
        lift();
    }
    if (s_pre && Relay::k1Closed()) {   /* the ramp is still to come */
        s_upMs = s_farMs = millis();
    }
    uint32_t   out;
    const bool there = Setpoints::vsetCode() == Setpoints::vsetTargetCode();
    if (!there) {
        s_upMs = millis();
    }
    if (!there || !back || !Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) || out + CFG_OUTSEQ_THERE_MV < (s_pre ? s_preMv : s_mv)) {
        s_farMs = millis();
    }
    if (s_st == St::Off || !SourceEnable::cosOn() || msSince(s_farMs) >= CFG_OUTSEQ_THERE_MS || msSince(s_upMs) >= CFG_OUTSEQ_UP_MS) {
        s_up = false;
    }
    return s_up;
}
bool         OutputSeq::behindRelay()
{
    return s_st != St::Off && s_st != St::On && SourceEnable::cosOn() && (!Relay::k1Closed() || (s_pre && msSince(s_pullMs) < CFG_OUTSEQ_PULL_MS));
}
bool         OutputSeq::charging() { return s_st == St::Ramp && s_pre && s_charging && !Relay::k1Closed(); }

namespace OutputSeq {

void task()
{
    if (s_lent && !s_pre) {   /* the ramp has the capacitor: the current goes out again */
        uint32_t out;
        if (msSince(s_setMs) >= CFG_OUTSEQ_HIGH_MS || (Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS) && out >= s_liftMv + CFG_OUTSEQ_CHARGE_MV)) {
            rangeBack();
        }
    }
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
    if (start().ua == 0u) {
        return "set CURR first";
    }
    if (s_rel == Rel::Open) {
        return "output relay set to open";
    }
    if (const char *no = overLimit()) {
        return no;
    }
    const bool sweep = ZeroSweep::running();
    ZeroSweep::stop();
    if (SourceEnable::cosOn() && Relay::k1Closed()) {   /* the console turned it on */
        Setpoints::isetSetUa(start().ua);
        send();
        s_st = St::On;
        return nullptr;
    }
    s_why     = nullptr;
    s_startMs = millis();
    if (sweep && SourceEnable::cosOn() && !SelfTest::running()) {
        Setpoints::isetSetUa(start().ua);
        Setpoints::vsetMv(0u);
        s_st = St::Down;
        return nullptr;
    }
    Relay::openK1();
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
    s_buckOn  = false;
    s_st      = St::Buck;
    return nullptr;
}

PA_COLD void off()
{
    const bool starting = s_st != St::Off && s_st != St::On;
    ZeroAll::cancel();
    ZeroSweep::stop();   /* it starts again by itself */
    drop(starting ? "turned off" : nullptr);
}

St          state() { return s_st; }
const char *why() { return s_why; }

PA_COLD const char *setMv(uint32_t mv)
{
    if (SourceMode::active()) {
        return SourceMode::sequence() ? "sequence on" : "battery on";
    }
    if (mv > s_maxMv) {
        return "over the voltage ceiling";
    }
    s_mv    = mv;
    s_setMs = millis();
    if (Relay::discharging()) {   /* the output is off: kept for the next start. Refused, the old 15 V came on for 12 V set [V] 26.547 */
        return nullptr;
    }
    if ((s_st == St::Ramp && !s_pre) || s_st == St::On) {
        send();
    } else if (s_st == St::Off && SourceEnable::cosOn() && !ZeroSweep::running()) {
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
    if (SourceMode::sequence()) {
        return "sequence on";
    }
    if (ua > s_maxUa) {
        return "over the current ceiling";
    }
    s_ua = ua;
    if (s_st == St::Test || s_st == St::Ramp || s_st == St::On) {
        Setpoints::isetSetUa(ua);
    }
    return nullptr;
}

PA_COLD void keepMv(uint32_t mv) { s_mv = mv; }

uint32_t mv()
{
    /* A protection takes K1, EN_COS and then VSET to 0 from an interrupt; s_st stays On until the next pass. Read then, the 0 became
     * the user's set voltage and the next starts gave no current [V] 26.886. So the code first, then whether the output is on. */
    const uint16_t code = Setpoints::vsetUserCode();
    const uint32_t goal = Setpoints::goalMv();
    if (s_st == St::On && code != s_code && SourceEnable::cosOn() && Relay::k1Closed()) {   /* 'vout' on the console, a battery or a sequence */
        s_code          = code;
        const int32_t t = Setpoints::outUv(code);
        s_mv            = goal != 0u ? goal : (t > 0 ? ((uint32_t)t + 500u) / 1000u : 0u);
    }
    return s_mv;
}

uint32_t ua()
{
    const uint32_t step = SourceMode::stepUa();
    return step != 0u ? step : s_ua;
}

uint32_t maxMv() { return s_maxMv; }
uint32_t maxUa() { return s_maxUa; }

PA_COLD const char *setMaxMv(uint32_t v)
{
    if (mv() > v || SourceMode::topMv() > v) {
        return "lower the voltage first";
    }
    s_maxMv = v;
    return nullptr;
}

PA_COLD const char *setMaxUa(uint32_t v)
{
    if (ua() > v || SourceMode::topUa() > v) {
        return "lower the current limit first";
    }
    s_maxUa = v;
    return nullptr;
}

PA_COLD const char *setRelay(Rel r)
{
    if (r == Rel::Closed && s_st != St::On) {
        return "output off";
    }
    if (r == Rel::Open && s_st != St::Off) {
        off();
    }
    s_rel = r;
    return nullptr;
}

PA_COLD Rel relay()
{
    if (s_rel == Rel::Closed && s_st == St::Off) {
        s_rel = Rel::Auto;   /* the output went off, and the relay with it */
    }
    return s_rel;
}

PA_COLD void forget()
{
    s_mv = s_ua = 0u;
    s_rel = Rel::Auto;
}

PA_COLD bool settled()
{
    if (s_st == St::Off || (s_st == St::On && SourceMode::active())) {   /* a battery's voltage never stands still */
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
