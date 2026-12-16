#include "board/ChargePump.h"
#include "board/Acq.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/PumpMon.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

bool              s_pump  = false;
ChargePump::Range s_range = ChargePump::Range::Auto;
volatile ChargePump::Hold s_hold = ChargePump::Hold::None;   /* chatter hold: the EXTI handler clears Mid */

/* TIM11 counts HCLK, no prescaler: RM 3.3.1 Figure 3-2, TIM11 is clocked from HCLK (after FPRE) whichever core
 * programs it, so CFG_HCLK_HZ here on V5F too, not the 400 MHz V5F core clock. */
constexpr uint32_t kTop  = CFG_HCLK_HZ / CFG_PUMP_HZ;                      /* counts per period: 400 / 800 */
constexpr uint32_t kHigh = kTop * CFG_PUMP_DUTY_PCT / 100u;                 /* counts high: 60 / 120 */
static_assert(kTop <= 65536u, "pump period over the 16-bit timer");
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
    Debug::printf("  pump %s, range %s%s", s_pump ? "on (250 kHz, 15 %)" : "off", rangeName(s_range),
                  s_hold == ChargePump::Hold::Mid    ? ", held mid (chatter)"
                  : s_hold == ChargePump::Hold::High ? ", held high (chatter)"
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
        } else {
            Debug::printf("  pump [0|1]\r\n");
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
            if (argc >= 3) {
                RangeCmp::extend(strcmp(argv[2], "0") != 0);
            }
            RangeCmp::extendReport();
            return;
        } else {
            Debug::printf("  range auto|high|mid|low|extend 0|1\r\n");
            return;
        }
    }
    report();
}

}  // namespace

void ChargePump::pump(bool on)
{
    TIM11->CH1CVR_32 = on ? kHigh : 0u;                            /* duty 0: the timer holds the pin low */
    TIM11->SWEVGR    = TIM_UG;                                     /* apply now, not at the next period */
    s_pump = on;
    if (!on && s_hold != Hold::None) {
        holdMid(false);   /* pump off clears the chatter hold */
        holdHigh(false);
        holdLow(false);
    }
    Acq::rangeChanged();   /* S12: pump off = both bypasses off = low range */
}

bool ChargePump::pumpOn() { return s_pump; }

const char *ChargePump::pumpOff()
{
    /* Pump off drops both bypass FETs: load current is forced through the 200 R 0805 (TEST-PLAN hazard 1). */
    static char why[48];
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

void ChargePump::range(Range r)
{
    /* LOW on a control = its bypass FET on. MOS_CTR1: the 2 R bypass (Q17). MOS_CTR2: the 200 R bypass (Q18). */
    s_hold = Hold::None;   /* any range set clears the hold: first, so the EXTI handler leaves the pins alone */
    const bool lowRange = (r == Range::Low);
    const bool midRange = (r == Range::Mid);
    digitalWrite(PIN_MOS_CTR1, (lowRange || midRange) ? HIGH : LOW);   /* controls first, then hand them over */
    digitalWrite(PIN_MOS_CTR2, lowRange ? HIGH : LOW);
    digitalWrite(PIN_MCU_OVERWRITE_MOS, (r == Range::Auto) ? LOW : HIGH);
    s_range = r;
    Acq::rangeChanged();   /* S12: the stream follows the range */
}

ChargePump::Range ChargePump::rangeNow() { return s_range; }

bool ChargePump::holdMid(bool on)
{
    if (!on) {
        if (s_hold == Hold::High || s_hold == Hold::Step || s_hold == Hold::Low) {
            return false;   /* not ours: holdHigh(false) releases it */
        }
        digitalWrite(PIN_MCU_OVERWRITE_MOS, s_range == Range::Auto ? LOW : HIGH);   /* comparators back first */
        s_hold = Hold::None;
        if (s_range == Range::Auto) {
            digitalWrite(PIN_MOS_CTR1, LOW);   /* controls back to the auto levels */
            digitalWrite(PIN_MOS_CTR2, LOW);
        }
        Acq::rangeChanged();
        return false;
    }
    if (s_range != Range::Auto || s_hold == Hold::High || s_hold == Hold::Step || s_hold == Hold::Low) {
        return false;   /* a range the user selected wins; a high or low hold wins */
    }
    digitalWrite(PIN_MOS_CTR1, HIGH);   /* mid: 2 R bypass off, 200 R bypass on, then hand them over */
    digitalWrite(PIN_MOS_CTR2, LOW);
    s_hold = Hold::Mid;
    digitalWrite(PIN_MCU_OVERWRITE_MOS, HIGH);
    if (s_hold != Hold::Mid) {
        digitalWrite(PIN_MCU_OVERWRITE_MOS, LOW);   /* the EXTI handler released it between the two lines */
        Acq::rangeChanged();
        return false;
    }
    Acq::rangeChanged();
    return true;
}

bool ChargePump::held() { return s_hold == Hold::Mid; }

bool ChargePump::holdHigh(bool on)
{
    if (!on) {
        if (s_hold != Hold::High && s_hold != Hold::Step) {
            return false;
        }
        digitalWrite(PIN_MCU_OVERWRITE_MOS, s_range == Range::Auto ? LOW : HIGH);   /* comparators back first */
        s_hold = Hold::None;
        if (s_range == Range::Auto) {
            digitalWrite(PIN_MOS_CTR1, LOW);   /* controls back to the auto levels */
            digitalWrite(PIN_MOS_CTR2, LOW);
        }
        Acq::rangeChanged();
        return false;
    }
    if (s_range != Range::Auto) {
        return false;   /* a range the user selected wins */
    }
    s_hold = Hold::High;   /* first: the EXTI handler only releases a mid hold, so it leaves the pins alone now */
    digitalWrite(PIN_MOS_CTR1, LOW);   /* high: both bypasses on, then hand them over (from mid: straight to high) */
    digitalWrite(PIN_MOS_CTR2, LOW);
    digitalWrite(PIN_MCU_OVERWRITE_MOS, HIGH);
    Acq::rangeChanged();
    return true;
}

bool ChargePump::holdLow(bool on)
{
    if (!on) {
        if (s_hold != Hold::Low && s_hold != Hold::None) {
            return false;   /* a mid or high hold took over; None = the interrupt released it: tidy the controls */
        }
        digitalWrite(PIN_MCU_OVERWRITE_MOS, s_range == Range::Auto ? LOW : HIGH);   /* comparators back first */
        s_hold = Hold::None;
        if (s_range == Range::Auto) {
            digitalWrite(PIN_MOS_CTR1, LOW);   /* controls back to the auto levels */
            digitalWrite(PIN_MOS_CTR2, LOW);
        }
        Acq::rangeChanged();
        return false;
    }
    if (s_range != Range::Auto || s_hold == Hold::High || s_hold == Hold::Step) {
        return false;
    }
    s_hold = Hold::Low;   /* first: an interrupt from here on finds the hold and releases it */
    digitalWrite(PIN_MOS_CTR1, HIGH);   /* low: both bypasses off */
    digitalWrite(PIN_MOS_CTR2, HIGH);
    digitalWrite(PIN_MCU_OVERWRITE_MOS, HIGH);
    if (s_hold != Hold::Low) {
        digitalWrite(PIN_MCU_OVERWRITE_MOS, LOW);   /* an interrupt released it between the lines */
        Acq::rangeChanged();
        return false;
    }
    Acq::rangeChanged();
    return true;
}

bool ChargePump::heldLow() { return s_hold == Hold::Low; }

bool ChargePump::stepMid()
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
    if ((s_hold == Hold::Mid || s_hold == Hold::Low) && s_range == Range::Auto) {
        digitalWrite(PIN_MCU_OVERWRITE_MOS, LOW);   /* one BCR write: the comparators decide again */
        s_hold = Hold::None;
        Acq::rangeChanged();
    }
}

void ChargePump::safe()
{
    pump(false);
    range(Range::Auto);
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

    digitalWrite(PIN_MCU_OVERWRITE_MOS, LOW);                       /* 10 k pull-down on the board; driven too */
    pinMode(PIN_MCU_OVERWRITE_MOS, OUTPUT);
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
        Fmt::format(detail, n, "CHRG_PWM not on TIM11 at %s", s_pump ? "15 %" : "duty 0");
        return Ladder::FAIL;
    }
    const Hold heldA  = s_hold;
    const bool forced = digitalRead(PIN_MCU_OVERWRITE_MOS) != 0;
    const Hold heldB  = s_hold;   /* changed in between = released by the EXTI handler: skip the level check */
    const bool want   = s_range != Range::Auto || heldA != Hold::None;
    if (pinModeRead(PIN_MCU_OVERWRITE_MOS) != OUTPUT || (heldA == heldB && forced != want)) {
        Fmt::format(detail, n, "MCU_OVERWRITE_MOS not driven %s", want ? "high" : "low");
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
             : heldB == Hold::Low  ? ", held low"
                                   : "");
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd ChargePump::cmds[] = {
    {"pump", "pump [0|1]: range-FET gate supply and CHR_PMP_VCC", cmdPump},
    {"range", "range auto|high|mid|low | extend 0|1: shunt bypass FETs, LOW hold", cmdRange},
};
const uint8_t ChargePump::kCmdCount = (uint8_t)(sizeof(ChargePump::cmds) / sizeof(ChargePump::cmds[0]));
