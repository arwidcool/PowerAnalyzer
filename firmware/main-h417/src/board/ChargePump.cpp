#include "board/ChargePump.h"
#include "board/CapModel.h"
#include "board/Gates.h"
#include "board/Setpoints.h"
#include "pa_age.h"
#include "board/Acq.h"
#include "system/Fmt.h"

#include <stdlib.h>
#include <string.h>

#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/Protect.h"
#include "board/PumpMon.h"
#include "board/RangeCmp.h"
#include "board/RangeTrip.h"
#include "board/Relay.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"

void ladderPumpAgain();   /* v5f/Ladder.cpp */

namespace {

bool              s_pump  = false;
bool              s_test  = false;   /* 'pump test 1': by hand, until 'pump test 0' or a reset */
enum class Up : uint8_t { Run, Pass, Fail };
Up                s_up = Up::Run;    /* boot check */
uint32_t          s_upMs, s_upMv, s_upTook;
uint32_t          s_upSeenMs, s_upGoodMs, s_upRunMs;
bool              s_upTry;             /* the check runs again, after the start */
ChargePump::Range s_range = ChargePump::Range::Auto;
ChargePump::Range s_asked = ChargePump::Range::Auto;   /* what the user set: s_range, but for the zero sweep */
bool              s_lent;
bool              s_go;       /* leaves a fixed range under load */
ChargePump::Range s_goTo;
uint32_t          s_goUs, s_goMv;
volatile ChargePump::Hold s_hold = ChargePump::Hold::None;   /* chatter hold: the EXTI handler clears Mid */

/* Range auto and no software range: the comparators have it. Not with fast gates: they change range without end there, so HIGH
 * is held (simulations/low-gate-2026-12-26, section 5). The hold first, an interrupt finds it. */
void autoPins()
{
    const bool high = Gates::fast();
    s_hold = high ? ChargePump::Hold::High : ChargePump::Hold::None;
    digitalWrite(PIN_MOS_CTR1, LOW);   /* the auto levels, and HIGH when forced */
    digitalWrite(PIN_MOS_CTR2, LOW);
    RangeTrip::force(high);
}

/* A hold is over */
void giveUp()
{
    if (s_range == ChargePump::Range::Auto && Gates::fast()) {
        autoPins();
    } else {
        RangeTrip::force(s_range != ChargePump::Range::Auto);   /* comparators back first */
        s_hold = ChargePump::Hold::None;
        if (s_range == ChargePump::Range::Auto) {
            digitalWrite(PIN_MOS_CTR1, LOW);   /* controls back to the auto levels */
            digitalWrite(PIN_MOS_CTR2, LOW);
        }
    }
    Acq::rangeChanged();
}

/* TIM11 counts HCLK, no prescaler: RM 3.3.1 Figure 3-2, TIM11 is clocked from HCLK (after FPRE) whichever core
 * programs it, so CFG_HCLK_HZ here on V5F too, not the 400 MHz V5F core clock. */
constexpr uint32_t kTop  = CFG_HCLK_HZ / CFG_PUMP_HZ;                      /* counts per period: 250 / 500 */
constexpr uint32_t kHigh = kTop * CFG_PUMP_DUTY_PCT / 100u;                 /* counts high: 40 / 80 */
static_assert(kTop <= 65536u, "pump period over the 16-bit timer");
static_assert(kTop == (CFG_ACQ_FIVE ? 1u : 2u) * CFG_ACQ_PERIOD_CNT, "pump period is not one (five) or two ADC frames");
static_assert(kTop * CFG_PUMP_DUTY_PCT % 100u == 0u, "pump duty is not a whole number of counts");
static_assert(CFG_HCLK_HZ % CFG_PUMP_HZ == 0u, "pump period is not a whole number of timer counts");
static_assert(kHigh > 0u && kHigh < kTop, "pump duty out of range");

const char *rangeName(ChargePump::Range r)
{
    switch (r) {
    case ChargePump::Range::High: return "high (both bypasses on, 20 mR)";
    case ChargePump::Range::Mid:  return "mid (200 R bypassed, 2 R in series)";
    case ChargePump::Range::Low:  return "low (both bypasses off, 202 R)";
    default:                      return "auto (comparators)";
    }
}

PA_COLD void report()
{
    Debug::printf("  %spump %s, range %s%s", s_test ? "TEST MODE, " : "", s_pump ? CFG_PUMP_HZ == 1000000u ? "on (1 MHz, 32 %)" : "on (400 kHz, 16 %)" : "off", rangeName(s_range),
                  s_hold == ChargePump::Hold::Mid    ? ", held mid (chatter)"
                  : s_hold == ChargePump::Hold::High ? Gates::fast() ? ", held high" : ", held high (chatter)"
                  : s_hold == ChargePump::Hold::Step ? ", held high, leaving via mid"
                  : s_hold == ChargePump::Hold::Low  ? ", held low (settled)"
                                                     : "");
    Debug::printf(" | HIGH_CMP %s, MID_CMP %s: %s", RangeCmp::highCmp() ? "high" : "low",
                  RangeCmp::midCmp() ? "high" : "low", RangeCmp::name(RangeCmp::decided()));
    uint32_t mv;
    bool     sat;
    char     a[CFG_FIXED_WIDTH];
    if (!PumpMon::mv(mv, sat, CFG_PUMP_VMON_MAX_AGE_MS)) {
        Debug::printf(", CHR_PMP_VCC no reading\r\n");
        return;
    }
    Debug::printf(", CHR_PMP_VCC %s%s V", sat ? "> " : "", Debug::fixed(a, sizeof(a), (int32_t)mv, 3));
    uint32_t out;
    if (!sat && Ovp::outMv(out, CFG_PUMP_VMON_MAX_AGE_MS)) {
        const int32_t d = (int32_t)mv - (int32_t)out;
        Debug::printf(" (OUT+ %s%s V)", d >= 0 ? "+ " : "- ", Debug::fixed(a, sizeof(a), d >= 0 ? d : -d, 3));
    }
    Debug::printf(", lowest %s V", Debug::fixed(a, sizeof(a), (int32_t)PumpMon::minMv(), 3));
    Debug::printf("\r\n");
}

PA_COLD void cmdPump(uint8_t argc, char **argv)
{
    if (argc >= 2) {
        if (strcmp(argv[1], "1") == 0) {
            ChargePump::pump(true);
        } else if (strcmp(argv[1], "0") == 0) {
            const char *why = ChargePump::pumpOff();
            if (why) {
                Debug::printf("  refused: %s\r\n", why);
                return;
            }
        } else if (argc >= 3 && strcmp(argv[1], "test") == 0) {
            s_test = strcmp(argv[2], "0") != 0;
            if (!s_test && SourceEnable::cosOn()) {
                ChargePump::pump(true);
            }
        } else if (argc >= 3 && strcmp(argv[1], "phase") == 0) {
            const uint32_t ns = (uint32_t)strtoul(argv[2], nullptr, 0);
            if (ns >= 1000000000u / CFG_PUMP_HZ) {
                Debug::printf("  pump phase 0..%u ns\r\n", (unsigned)(1000000000u / CFG_PUMP_HZ - 1u));
                return;
            }
            Acq::pumpPhase(ns);
        } else {
            Debug::printf("  pump [0|1|test 0|1|phase <ns>]\r\n");
            return;
        }
    }
    report();
}

PA_COLD void cmdRange(uint8_t argc, char **argv)
{
    if (argc >= 2) {
        if (strcmp(argv[1], "auto") == 0) {
            ChargePump::range(ChargePump::Range::Auto);
        } else if (strcmp(argv[1], "high") == 0) {
            ChargePump::range(ChargePump::Range::High);
        } else if (strcmp(argv[1], "mid") == 0) {
            ChargePump::range(ChargePump::Range::Mid);
        } else if (strcmp(argv[1], "low") == 0) {
            ChargePump::range(ChargePump::Range::Low);
        } else if (strcmp(argv[1], "extend") == 0) {
            RangeCmp::extendReport();
            return;
        } else if (strcmp(argv[1], "log") == 0) {
            RangeCmp::traceReport(argc >= 3);
            return;
        } else if (strcmp(argv[1], "time") == 0) {
            RangeCmp::timeNext(argc >= 3 && strcmp(argv[2], "down") == 0, argc >= 3 && strcmp(argv[2], "high") == 0);
            return;
        } else if (strcmp(argv[1], "parts") == 0) {
            if (argc >= 3) {
                const char *why = strcmp(argv[2], "new") == 0 ? RangeCmp::parts(true) : strcmp(argv[2], "old") == 0 ? RangeCmp::parts(false) : "old or new";
                if (why != nullptr) {
                    Debug::printf("  refused: %s\r\n", why);
                    return;
                }
            }
            RangeCmp::partsReport();
            return;
        } else if (strcmp(argv[1], "limit") == 0) {
            if (argc >= 4) {
                RangeCmp::limit(strcmp(argv[2], "low") == 0, (uint32_t)strtoul(argv[3], nullptr, 0));
            }
            RangeCmp::extendReport();
            return;
        } else {
            Debug::printf("  range auto|high|mid|low|extend|time [down|high]|limit low <uA>|limit mid <mA>|parts [old|new]\r\n");
            return;
        }
    }
    report();
}

}  // namespace

void ChargePump::pump(bool on)
{
    TIM11->CH1CVR_32 = on ? kHigh : 0u;                            /* duty 0: the timer holds the pin low */
    /* Taken at the next period, 2.5 us at most. No TIM_UG: it zeroes the counter, the pump loses its place against the
     * samples (Acq lockPump) and the current zero moves, up to 40 uA in MID from one start to the next [V] S19. */
    s_pump = on;
    if (!on && s_hold != Hold::None) {
        giveUp();   /* pump off clears every hold */
    }
    Acq::rangeChanged();   /* S12: pump off = both bypasses off = low range */
}

bool ChargePump::pumpOn() { return s_pump; }

bool ChargePump::testMode() { return s_test; }

PA_COLD const char *ChargePump::notUp()
{
    uint32_t mv;
    bool     sat;
    if (s_test) {
        return nullptr;
    }
    if (!s_pump) {
        return "charge pump off";
    }
    if (!PumpMon::mv(mv, sat, CFG_PUMP_VMON_MAX_AGE_MS)) {
        return "charge pump voltage not read";
    }
    return sat || mv >= CFG_PUMP_START_MIN_MV ? nullptr : "charge pump voltage low";
}

PA_COLD Ladder::Status ChargePump::upBegin()
{
    pump(true);
    s_up   = Up::Run;
    s_upMs = millis();
    return Ladder::WAIT;
}

PA_COLD Ladder::Status ChargePump::upVerify(char *detail, size_t n)
{
    PumpMon::task();
    if (s_up == Up::Run) {
        const uint32_t dt  = millis() - s_upMs;
        bool           sat = false;
        (void)PumpMon::mv(s_upMv, sat, CFG_PUMP_VMON_MAX_AGE_MS);
        if (!sat && s_upMv < CFG_PUMP_START_MIN_MV && dt < CFG_PUMP_TEST_MS) {
            Fmt::format(detail, n, "pump on, waiting");
            return Ladder::WAIT;
        }
        s_up     = sat || s_upMv >= CFG_PUMP_START_MIN_MV ? Up::Pass : Up::Fail;
        s_upTook = dt;
        pump(false);
    }
    char b[CFG_FIXED_WIDTH];
    Fmt::format(detail, n, "CHR_PMP_VCC %s V in %lu ms, min %u.0 V", Debug::fixed(b, sizeof(b), (int32_t)s_upMv, 3),
                (unsigned long)s_upTook, (unsigned)(CFG_PUMP_START_MIN_MV / 1000u));
    return s_up == Up::Pass ? Ladder::OK : Ladder::FAIL;
}

void ChargePump::align(uint32_t cnt) { TIM11->CNT_32 = cnt % kTop; }

PA_COLD const char *ChargePump::pumpOff()   /* console */
{
    /* Pump off drops both bypass FETs: load current is forced through the 200 R 0805 (TEST-PLAN hazard 1). */
    static char why[48];
    if (SourceEnable::cosOn() && !s_test) {
        return "output on: pump test 1 first";
    }
    if (Relay::k1Closed()) {
        uint32_t ma;
        if (!OutCurrent::ma(ma, CFG_IOUT_MAX_AGE_MS)) {
            return "K1 closed, no current reading";
        }
        if (ma > CFG_PUMP_OFF_MAX_MA) {
            Fmt::format(why, sizeof(why), "K1 closed, %lu mA out (max %u)", (unsigned long)ma, (unsigned)CFG_PUMP_OFF_MAX_MA);
            return why;
        }
    }
    pump(false);
    return nullptr;
}

PA_COLD void ChargePump::range(Range r)
{
    s_asked = r;
    if (!s_lent) {
        go(r);
    }
}

PA_COLD void ChargePump::lend(Range r)
{
    s_lent = true;
    go(r);
}

PA_COLD void ChargePump::giveBack()
{
    if (s_lent) {
        s_lent = false;
        go(s_asked);
    }
}

ChargePump::Range ChargePump::asked() { return s_asked; }

bool ChargePump::going() { return s_go; }

/* How far OUT+ would jump at the next step, mV */
static uint32_t leaveMv(bool low)
{
    uint32_t       seq;
    const uint32_t ma = OutCurrent::ua(seq) / 1000u;
    const uint32_t v  = low ? CFG_LEAVE_LOW_MV + ma * CFG_LEAVE_LOW_PCT / 100u : ma * CFG_LEAVE_MID_PCT / 100u, most = low ? CFG_LEAVE_LOW_MAX_MV : CFG_LEAVE_MID_MAX_MV;
    return v < most ? v : most;
}

/* To another range. Out of a fixed one that carries more than it reads: by task() */
PA_COLD void ChargePump::go(Range r)   /* a range set by hand, a calibration, the zero sweep */
{
    uint32_t seq;
    s_goTo = r;
    if (s_go) {
        return;   /* under way: it ends there */
    }
    const bool fixed = s_range == Range::Low || s_range == Range::Mid;
    if (!fixed || r == s_range || r == Range::Low || RangeCmp::over() == 0u || !SourceEnable::cosOn() || OutCurrent::ua(seq) < CFG_LEAVE_MIN_UA) {
        apply(r);
        return;
    }
    s_go   = true;
    s_goUs = micros();
    s_goMv = leaveMv(s_range == Range::Low);
    Setpoints::sag(s_goMv * CFG_LEAVE_SAG_PCT / 100u);
}

/* On USB-C the unit starts on 5 V, where the pump cannot reach its voltage: the start check fails for a true reason. Once the
 * input is good and nothing uses the pump, the same check runs again, and only its pass takes the fault away. */
PA_COLD static void upAgain()
{
    uint32_t mv = 0u, out = 0u;
    bool     sat = false;
    /* The pump is at work for the output or the start zero: 7 V over OUT+ is the same proof, and a harder one than unloaded. */
    if (s_pump && !s_upTry && PumpMon::mv(mv, sat, CFG_PUMP_VMON_MAX_AGE_MS) && Ovp::outMv(out, CFG_PUMP_VMON_MAX_AGE_MS)) {
        if ((sat || mv >= out + CFG_PUMP_START_MIN_MV) && msSince(s_upRunMs) >= CFG_PUMP_AGAIN_MS) {
            s_up   = Up::Pass;
            s_upMv = mv - out;
            ladderPumpAgain();
        } else if (!sat && mv < out + CFG_PUMP_START_MIN_MV) {
            s_upRunMs = millis();
        }
        return;
    }
    s_upRunMs = millis();
    if (!Protect::vinMv(mv, CFG_SUPPLY_MAX_AGE_MS) || mv < CFG_SUPPLY_LOW_MV + CFG_SUPPLY_HYST_MV || SourceEnable::cosOn() || Relay::k1Closed() || s_test) {
        s_upGoodMs = millis();
        if (s_upTry) {   /* the output or the console has the pump now */
            s_upTry = false;
            s_up    = Up::Fail;
            if (!SourceEnable::cosOn() && !Relay::k1Closed() && !s_test) {
                ChargePump::pump(false);   /* the input fell */
            }
        }
        return;
    }
    if (msSince(s_upGoodMs) < CFG_PUMP_AGAIN_MS) {
        return;
    }
    if (!s_upTry) {
        if (s_pump) {
            return;
        }
        s_upTry = true;
        (void)ChargePump::upBegin();
        return;
    }
    char d[8];
    if (ChargePump::upVerify(d, sizeof(d)) == Ladder::WAIT) {
        return;
    }
    s_upTry    = false;
    s_upGoodMs = millis();
    ladderPumpAgain();   /* says it on the console, a pass clears the fault */
}

void ChargePump::task()
{
    if (s_up != Up::Pass && msSince(s_upSeenMs) >= CFG_PUMP_POLL_MS) {
        s_upSeenMs = millis();
        upAgain();
    }
    if (s_go) {
        leave();
    }
}

/* Out of a fixed range under load, some ms, once */
PA_COLD void ChargePump::leave()
{
    uint32_t       uv   = 0u;
    const uint32_t want = Setpoints::goalMv();
    const bool     on   = SourceEnable::cosOn();
    const bool     down = want == 0u || !CapModel::outUvNow(uv) || uv / 1000u + s_goMv <= want + CFG_LEAVE_NEAR_MV;
    if (on && !down && usSince(s_goUs) < CFG_LEAVE_WAIT_US) {
        return;
    }
    if (on && s_range == Range::Low && s_goTo != Range::Mid) {   /* the 200 R first */
        const uint32_t mv = leaveMv(false);
        apply(Range::Mid);
        s_goMv = mv;
        s_goUs = micros();
        Setpoints::sag(mv * CFG_LEAVE_SAG_PCT / 100u);
        return;
    }
    s_go = false;
    apply(s_goTo);
    Setpoints::sag(0u);
}

void ChargePump::apply(Range r)
{
    /* LOW on a control = its bypass FET on. MOS_CTR1: the 2 R bypass (Q17). MOS_CTR2: the 200 R bypass (Q18). */
    s_hold = Hold::None;   /* any range set clears the hold: first, so the EXTI handler leaves the pins alone */
    Acq::unwatch();        /* a trip still armed keeps the coarser shunt read [V] 26.480 */
    Acq::readAs(0u);
    const bool lowRange = (r == Range::Low);
    const bool midRange = (r == Range::Mid);
    if (r == Range::Auto) {
        autoPins();
    } else {
        digitalWrite(PIN_MOS_CTR1, (lowRange || midRange) ? HIGH : LOW);   /* controls first, then hand them over */
        digitalWrite(PIN_MOS_CTR2, lowRange ? HIGH : LOW);
        RangeTrip::force(true);
    }
    s_range = r;
    Acq::rangeChanged();   /* S12: the stream follows the range */
}

ChargePump::Range ChargePump::rangeNow() { return s_range; }

PA_COLD bool ChargePump::holdMid(bool on)
{
    if (!on) {
        if (s_hold == Hold::High || s_hold == Hold::Step || heldFine()) {
            return false;   /* not ours: holdHigh(false) releases it */
        }
        giveUp();
        return false;
    }
    if (s_range != Range::Auto || s_hold == Hold::High || s_hold == Hold::Step || heldFine()) {
        return false;   /* a range the user selected wins; a high or low hold wins */
    }
    digitalWrite(PIN_MOS_CTR1, HIGH);   /* mid: 2 R bypass off, 200 R bypass on, then hand them over */
    digitalWrite(PIN_MOS_CTR2, LOW);
    s_hold = Hold::Mid;
    RangeTrip::force(true);
    if (s_hold != Hold::Mid) {
        RangeTrip::force(false);   /* the EXTI handler released it between the two lines */
        Acq::rangeChanged();
        return false;
    }
    Acq::rangeChanged();
    return true;
}

bool ChargePump::held() { return s_hold == Hold::Mid; }

PA_COLD bool ChargePump::holdHigh(bool on)
{
    if (!on) {
        if (s_hold != Hold::High && s_hold != Hold::Step) {
            return false;
        }
        giveUp();
        return false;
    }
    if (s_range != Range::Auto) {
        return false;   /* a range the user selected wins */
    }
    s_hold = Hold::High;   /* first: the EXTI handler only releases a mid hold, so it leaves the pins alone now */
    digitalWrite(PIN_MOS_CTR1, LOW);   /* high: both bypasses on, then hand them over (from mid: straight to high) */
    digitalWrite(PIN_MOS_CTR2, LOW);
    RangeTrip::force(true);
    Acq::rangeChanged();
    return true;
}

bool ChargePump::holdFine(Hold h)
{
    if (s_range != Range::Auto || (h != Hold::Low && h != Hold::Fine && h != Hold::Top)) {
        return false;   /* a range the user selected wins */
    }
    s_hold = h;   /* first: an interrupt from here on finds the hold and releases it */
    digitalWrite(PIN_MOS_CTR1, h == Hold::Top ? LOW : HIGH);   /* 2 R bypass on in high only */
    digitalWrite(PIN_MOS_CTR2, h == Hold::Low ? HIGH : LOW);   /* 200 R bypass off in low only */
    RangeTrip::force(true);
    Acq::markPins();   /* 'range time': the pins have the range now */
    if (s_hold != h) {
        RangeTrip::force(false);   /* an interrupt released it between the lines */
        Acq::rangeChanged();
        return false;
    }
    Acq::rangeChanged();
    return true;
}

void ChargePump::releaseFine()
{
    if (!heldFine() && s_hold != Hold::None) {
        return;   /* another hold took over; None = the trip released it: tidy the controls */
    }
    giveUp();
}

PA_COLD void ChargePump::park()
{
    if (s_range == Range::Auto && !heldFine()) {
        autoPins();
        Acq::rangeChanged();
    }
}

bool ChargePump::heldLow() { return s_hold == Hold::Low; }
bool ChargePump::heldFine() { return s_hold == Hold::Low || s_hold == Hold::Fine || s_hold == Hold::Top; }

PA_COLD bool ChargePump::stepMid()
{
    if (s_hold != Hold::High || s_range != Range::Auto) {
        return false;
    }
    s_hold = Hold::Step;
    digitalWrite(PIN_MOS_CTR1, HIGH);   /* 2 R bypass off: forced MID, MCU_OVERWRITE_MOS stays high */
    Acq::rangeChanged();
    return true;
}

bool ChargePump::heldHigh() { return s_hold == Hold::High || s_hold == Hold::Step; }

ChargePump::Hold ChargePump::holdNow() { return s_hold; }

void ChargePump::releaseHoldIsr()
{
    if ((s_hold == Hold::Mid || heldFine()) && s_range == Range::Auto) {
        RangeTrip::force(false);   /* one register write: the comparators decide again */
        s_hold = Hold::None;
        Acq::rangeChanged();
    }
}

void ChargePump::safe()
{
    pump(false);
    s_lent  = false;
    s_go    = false;
    s_asked = Range::Auto;
    apply(Range::Auto);
}

PA_COLD Ladder::Status ChargePump::begin()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_TIM11, ENABLE);
    TIM11->CTLR1     = 0u;
    TIM11->PSC       = 0u;
    TIM11->ATRLR_32  = kTop - 1u;
    TIM11->CH1CVR_32 = 0u;
    TIM11->CHCTLR1   = TIM_OCMode_PWM1 | TIM_OCPreload_Enable;     /* high while CNT < CH1CVR */
    TIM11->CCER      = TIM_CC1E;                                    /* active high */
    TIM11->CTLR1     = TIM_ARPE | TIM_CEN;
    TIM11->SWEVGR    = TIM_UG;
    /* Pins drove CHRG_PWM low as a GPIO first; from here TIM11 owns it, at duty 0 until 'pump 1'. */
    pinAlternate(PIN_CHRG_PWM, CFG_TIM11_AF, GPIO_Mode_AF_PP, GPIO_Speed_High);

    RangeTrip::begin();   /* TIM1 drives MCU_OVERWRITE_MOS from here; 10 k pull-down on the board */
    safe();
    return Ladder::OK;
}

PA_COLD Ladder::Status ChargePump::verify(char *detail, size_t n)
{
    const bool clk = (RCC->HB2PCENR & RCC_HB2Periph_TIM11) != 0u;
    const bool run = (TIM11->CTLR1 & TIM_CEN) != 0u && TIM11->ATRLR_32 == kTop - 1u;
    if (!clk || !run) {
        Fmt::format(detail, n, "TIM11 clk %u running %u", clk, run);
        return Ladder::FAIL;
    }
    if (pinModeRead(PIN_CHRG_PWM) != ALTERNATE || TIM11->CH1CVR_32 != (s_pump ? kHigh : 0u)) {
        Fmt::format(detail, n, "CHRG_PWM not on TIM11 at %s", s_pump ? "16 %" : "duty 0");
        return Ladder::FAIL;
    }
    if (!RangeTrip::ok()) {
        Fmt::format(detail, n, "range override failed its boot test");
        return Ladder::FAIL;
    }
    const Hold heldA  = s_hold;
    const bool forced = RangeTrip::forcedOrHigh();
    const Hold heldB  = s_hold;   /* changed in between = released by the EXTI handler: skip the level check */
    const bool want   = s_range != Range::Auto || heldA != Hold::None;
    if (!RangeTrip::onTimer() || (heldA == heldB && forced != want)) {
        Fmt::format(detail, n, "MCU_OVERWRITE_MOS not driven %s by TIM1", want ? "high" : "low");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "pump %s, range %s%s", s_pump ? "on" : "off",
             s_range == Range::Auto ? "auto"
             : s_range == Range::High ? "high"
             : s_range == Range::Mid  ? "mid"
                                      : "low",
             heldB == Hold::Mid    ? ", held mid"
             : heldB == Hold::High ? ", held high"
             : heldB == Hold::Step ? ", held high, leaving via mid"
             : heldB == Hold::Low  ? ", low, trip armed"
             : heldB == Hold::Fine ? ", mid, trip armed"
             : heldB == Hold::Top  ? ", high by software"
                                   : "");
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd ChargePump::cmds[] = {
    {"pump", "pump [0|1]: range-FET gate supply and CHR_PMP_VCC", cmdPump},
    {"range", "range auto|high|mid|low | extend 0|1 | limit low <uA> | limit mid <mA> | time [down|high] | parts [old|new]: current range, software auto-range", cmdRange},
};
const uint8_t ChargePump::kCmdCount = (uint8_t)(sizeof(ChargePump::cmds) / sizeof(ChargePump::cmds[0]));
