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

bool s_ok;

/* The pin level after a write has gone through: the read back of the register orders it on the bus, the first pin
 * reads pass the input synchroniser. */
PA_COLD bool levelAfterWrite()
{
    (void)TIM1->CH4CVR;
    (void)digitalRead(PIN_MCU_OVERWRITE_MOS);
    (void)digitalRead(PIN_MCU_OVERWRITE_MOS);
    (void)digitalRead(PIN_MCU_OVERWRITE_MOS);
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
    TIM1->CTLR1   = 0u;   /* the counter never runs */
    TIM1->PSC     = 0u;
    TIM1->ATRLR   = 0xFFFFu;
    TIM1->CHCTLR2 = kLow;
    TIM1->CH4CVR  = 0u;
    TIM1->SWEVGR  = TIM_UG;
    TIM1->CCER    = TIM_CC4E;   /* active high */
    TIM1->BDTR    = TIM_MOE;
    pinAlternate(PIN_MCU_OVERWRITE_MOS, CFG_TIM1_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);

    /* the compare, on the pin: one code under, at and over two limits, both ways */
    bool good = !levelAfterWrite();
    force(true);
    good &= levelAfterWrite();
    static const uint16_t kLimits[] = {CFG_TRIP_TEST_LO, CFG_TRIP_TEST_HI};
    for (const uint16_t lim : kLimits) {
        force(true);
        arm();
        limit(lim);
        good &= levelFor((uint16_t)(lim - 1u)) && levelFor(lim) && !levelFor((uint16_t)(lim + 1u)) && levelFor(lim) &&
                !levelFor(kBlank) && levelFor(0u);
    }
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

/* Under the limit before the mode changes: the output only follows a change of the comparison (RM OCxM note). */
void arm()
{
    TIM1->CNT     = kBlank;
    TIM1->CH4CVR  = 0u;
    TIM1->CHCTLR2 = kCmp;
}

void limit(uint16_t code) { TIM1->CNT = code; }

void clearSample() { TIM1->CH4CVR = 0u; }

volatile void *sampleReg() { return &TIM1->CH4CVR; }

bool onTimer()
{
    return pinModeRead(PIN_MCU_OVERWRITE_MOS) == ALTERNATE && (TIM1->BDTR & TIM_MOE) != 0u &&
           (TIM1->CCER & TIM_CC4E) != 0u;
}

}  // namespace RangeTrip
