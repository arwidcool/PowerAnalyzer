#include "board/Backlight.h"

#include "board/Pins.h"

#include <stdlib.h>

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"

#include "board/Clock.h"

static_assert(PIN_PWM_BACKLIGHT == PB6, "TIM4 CH1 = PB6 (no remap)");

namespace {

constexpr uint16_t kOc1Pwm1 = 0x0060u;   /* CHCTLR1 OC1M = 110 */

uint8_t s_level;

uint32_t arr() { return Clock::hclkHz() / CFG_TIM4_HZ - 1u; }   /* TIM4 counts at 2 x PCLK1 = HCLK */

}  // namespace

PA_COLD void Backlight::timerStart()
{
    if (TIM4->CTLR1 & TIM_CEN) {
        return;
    }
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);
    TIM4->PSC    = 0u;
    TIM4->ATRLR  = (uint16_t)arr();
    TIM4->SWEVGR = TIM_UG;
    TIM4->CTLR1  = TIM_ARPE | TIM_CEN;
}

PA_COLD Ladder::Status Backlight::begin()
{
    timerStart();
    TIM4->ATRLR = (uint16_t)arr();   /* already counting when the loader kept the screen lit */
    set(Pins::light());              /* 0 after a power-on: dark */
    TIM4->CHCTLR1 = (uint16_t)((TIM4->CHCTLR1 & 0xFF00u) | kOc1Pwm1 | TIM_OC1PE);
    TIM4->CCER |= TIM_CC1E;
    pinAlternate(PIN_PWM_BACKLIGHT, true);
    return Ladder::OK;
}

/* Reads TIM4 back: counting at 25 kHz, CH1 PWM with its output on. */
PA_COLD Ladder::Status Backlight::verify(char *detail, size_t n)
{
    const bool ok = (TIM4->CTLR1 & TIM_CEN) && TIM4->ATRLR == arr() && (TIM4->CCER & TIM_CC1E) &&
                    (TIM4->CHCTLR1 & (TIM_OC1M | TIM_OC1PE)) == (kOc1Pwm1 | TIM_OC1PE);
    if (!ok) {
        Fmt::format(detail, n, "TIM4 CTLR1 0x%04x ARR %u CCER 0x%04x", (unsigned)TIM4->CTLR1, (unsigned)TIM4->ATRLR,
                    (unsigned)TIM4->CCER);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "TIM4 CH1 %lu Hz, %u %%", (unsigned long)CFG_TIM4_HZ, (unsigned)s_level);
    return Ladder::OK;
}

void Backlight::set(uint8_t percent)
{
    if (percent > 100u) {
        percent = 100u;
    }
    s_level      = percent;
    Pins::saveLight(percent);
    TIM4->CH1CVR = (uint16_t)((arr() + 1u) * percent * percent / 10000u);
}

uint8_t Backlight::level() { return s_level; }

void Backlight::retune()
{
    TIM4->ATRLR = (uint16_t)arr();
    set(s_level);
}

PA_COLD static void cmdBl(uint8_t argc, char **argv)
{
    if (argc > 1u) {
        const long v = strtol(argv[1], nullptr, 10);
        if (v < 0 || v > 100) {
            Debug::printf("  bl <0-100>\r\n");
            return;
        }
        Backlight::set((uint8_t)v);
    }
    Debug::printf("  backlight %u %%  duty %u of %u\r\n", (unsigned)Backlight::level(), (unsigned)TIM4->CH1CVR,
                  (unsigned)(TIM4->ATRLR + 1u));
}

PA_COLD_DATA const Console::Cmd Backlight::cmds[] = {
    {"bl", "backlight: bl <0-100>, no value shows it", cmdBl},
};
const uint8_t Backlight::kCmdCount = sizeof(Backlight::cmds) / sizeof(Backlight::cmds[0]);
