#include "board/RangeTrip.h"

#include "system/Arduino_h417.h"

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

constexpr uint32_t kLine = 1u << (PIN_MCU_OVERWRITE_MOS & 15u);
static_assert((PIN_MCU_OVERWRITE_MOS & 15u) == CFG_TRIP_EXTI_BIT, "the EXTI15_8 handler knows the line");

/* CH4 is the high byte of CHCTLR2; CH3 is not used. No preload: a new compare value counts at once (RM CHCTLR2). */
constexpr uint16_t kLow  = (uint16_t)(TIM_ForcedAction_InActive << 8);
constexpr uint16_t kHigh = (uint16_t)(TIM_ForcedAction_Active << 8);
constexpr uint16_t kCmp  = (uint16_t)(TIM_OCMode_PWM2 << 8);
constexpr uint16_t kBlank = 0xFFFFu;
constexpr uint16_t kSpan  = CFG_TRIP_RELOAD_CNT;   /* the counter stays within this many codes of its reload value */
constexpr uint16_t kSmsReset = TIM_SMS_2;          /* 100: TRGI loads the counter */

bool s_ok;

/* The pin level after a write has gone through: the read back of the register orders it on the bus, the first pin
 * reads pass the input synchroniser. */
PA_COLD bool levelAfterWrite()
{
    (void)TIM1->CH4CVR;
    for (uint8_t k = 0u; k < CFG_TRIP_SETTLE_READS; k++) {   /* a new limit counts from the next reload */
        (void)digitalRead(PIN_MCU_OVERWRITE_MOS);
    }
    return digitalRead(PIN_MCU_OVERWRITE_MOS) != 0;
}

PA_COLD bool levelFor(uint16_t sample)
{
    TIM1->CH4CVR = sample;
    return levelAfterWrite();
}

}  // namespace

namespace RangeTrip {

PA_COLD void begin()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_TIM1 | RCC_HB2Periph_AFIO, ENABLE);
    /* The output is worked out again only on a counter clock, also in the forced modes [V] HW-26 26.20: a standing
     * counter froze the pin. So TIM1 counts down from ATRLR (the limit) and TIM3 reloads it every kSpan clocks. */
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM3, ENABLE);
    TIM3->CTLR1    = 0u;
    TIM3->PSC      = 0u;
    TIM3->ATRLR_32 = kSpan - 1u;
    TIM3->CTLR2    = TIM_MMS_1;   /* TRGO = update */
    TIM3->SWEVGR   = TIM_UG;
    TIM3->CTLR1    = TIM_CEN;
    TIM1->CTLR1   = 0u;
    TIM1->PSC     = 0u;
    TIM1->ATRLR   = kBlank;
    TIM1->SMCFGR  = TIM_TS_ITR2;               /* TIM1 ITR2 = TIM3 TRGO (RM Table 14-2); TS only with SMS 0 */
    TIM1->SMCFGR  = TIM_TS_ITR2 | kSmsReset;
    TIM1->CHCTLR2 = kLow;
    TIM1->CH4CVR  = 0u;
    TIM1->SWEVGR  = TIM_UG;
    TIM1->CCER    = TIM_CC4E;   /* active high */
    TIM1->BDTR    = TIM_MOE;
    TIM1->CTLR1   = TIM_DIR | TIM_CEN;
    pinAlternate(PIN_MCU_OVERWRITE_MOS, CFG_TIM1_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);

    /* the compare, on the pin: at and over two limits, both ways */
    bool good = !levelAfterWrite();
    force(true);
    good &= levelAfterWrite();
    static const uint16_t kLimits[] = {CFG_TRIP_TEST_LO, CFG_TRIP_TEST_HI};
    for (const uint16_t lim : kLimits) {
        force(true);
        arm();
        limit(lim);
        good &= levelFor((uint16_t)(lim - 1u)) && levelFor(lim) && !levelFor((uint16_t)(lim + kSpan + 1u)) && levelFor(lim) &&
                !levelFor(kBlank) && levelFor(0u);
    }
    force(true);
    good &= levelFor(kBlank) && levelFor(0u);   /* forced: not even a full-scale sample trips */
    force(false);
    good &= !levelAfterWrite();
    s_ok = good;

    GPIO_EXTILineConfig((uint8_t)(PIN_MCU_OVERWRITE_MOS >> 4), CFG_TRIP_EXTI_BIT);
    EXTI->RTENR &= ~kLine;
    EXTI->FTENR |= kLine;
    EXTI->INTFR = kLine;
    EXTI->INTENR |= kLine;
    NVIC_EnableIRQ(EXTI15_8_IRQn);
}

bool ok() { return s_ok; }

void force(bool high) { TIM1->CHCTLR2 = high ? kHigh : kLow; }

bool forcedOrHigh() { return digitalRead(PIN_MCU_OVERWRITE_MOS) != 0; }

void edgeOff()
{
    (void)digitalRead(PIN_MCU_OVERWRITE_MOS);   /* a fall right before force() is through the synchroniser */
    EXTI->INTFR = kLine;
}

/* Under the limit before the mode changes: the output only follows a change of the comparison (RM OCxM note). */
void arm()
{
    TIM1->ATRLR   = kBlank;
    TIM1->CH4CVR  = 0u;
    TIM1->CHCTLR2 = kCmp;
}

/* A sample at the limit never trips, one over limit + kSpan always does. */
void limit(uint16_t code) { TIM1->ATRLR = code > kBlank - kSpan ? kBlank : (uint16_t)(code + kSpan); }

void clearSample() { TIM1->CH4CVR = 0u; }

void sample(uint16_t code) { TIM1->CH4CVR = code; }

volatile void *sampleReg() { return &TIM1->CH4CVR; }

PA_COLD bool onTimer()
{
    return pinModeRead(PIN_MCU_OVERWRITE_MOS) == ALTERNATE && (TIM1->BDTR & TIM_MOE) != 0u &&
           (TIM1->CCER & TIM_CC4E) != 0u && (TIM1->CTLR1 & TIM_CEN) != 0u && (TIM3->CTLR1 & TIM_CEN) != 0u;
}

}  // namespace RangeTrip
