#include "board/Clock.h"

#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/DbgUart_v203.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Fmt.h"

static_assert(CFG_HCLK_HZ <= 144000000u, "V203 SYSCLK limit");
static_assert(CFG_PLL_MUL == 5u, "RCC_PLLMULL5 below: change both together");
static_assert(CFG_PCLK1_DIV == 2u && CFG_PCLK2_DIV == 1u, "RCC_PPRE1_DIV2 / RCC_PPRE2_DIV1 below: change both together");
static_assert((CFG_HCLK_HZ / CFG_PCLK2_DIV) % 1000000u == 0u, "PCLK2 a whole MHz: the 1 Mbaud link divider is exact");

namespace {

enum class State : uint8_t { Idle, WaitHse, WaitPll, WaitTx, Done, Failed };

State    s_state = State::Idle;
bool     s_onPll;
bool     s_hseLost;

bool onPll() { return (RCC->CFGR0 & RCC_SWS) == RCC_SWS_PLL; }

/* The one switch: dividers and SW in one store, then the console divider and the tick. Interrupts off, so nothing
 * runs at the new clock with an old divider. The PLL is locked and the console is idle before this is called. */
void switchToPll()
{
    uint32_t g;
    __asm volatile("csrr %0, 0x800" : "=r"(g));
    __disable_irq();
    const uint32_t c = RCC->CFGR0 & ~(RCC_SW | RCC_HPRE | RCC_PPRE1 | RCC_PPRE2);
    RCC->CFGR0       = c | RCC_HPRE_DIV1 | RCC_PPRE1_DIV2 | RCC_PPRE2_DIV1 | RCC_SW_PLL;
    DbgUart::rebaud(CFG_HCLK_HZ / CFG_PCLK1_DIV);
    tickRetune(CFG_HCLK_HZ);
    s_onPll = true;
    __asm volatile("csrw 0x800, %0" : : "r"(g));
}

}  // namespace

PA_COLD Ladder::Status Clock::begin()
{
    if (onPll()) {   /* a warm restart that kept the PLL: nothing to do */
        s_state = State::Done;
        s_onPll = true;
        return Ladder::OK;
    }
    RCC->CTLR |= RCC_HSEON;
    s_state = State::WaitHse;
    return Ladder::WAIT;
}

/* One step per call: polled once per pass by the ladder while it says WAIT. */
PA_COLD Ladder::Status Clock::verify(char *detail, size_t n)
{
    switch (s_state) {
        case State::WaitHse:
            if ((RCC->CTLR & RCC_HSERDY) == 0u) {
                return Ladder::WAIT;
            }
            /* PLL from HSE undivided, x5. The bus dividers stay as they are until the switch. */
            RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_PLLSRC | RCC_PLLXTPRE | RCC_PLLMULL)) | RCC_PLLSRC_HSE | RCC_PLLMULL5;
            RCC->CTLR |= RCC_PLLON;
            s_state = State::WaitPll;
            return Ladder::WAIT;
        case State::WaitPll:
            if ((RCC->CTLR & RCC_PLLRDY) == 0u) {
                return Ladder::WAIT;
            }
            s_state = State::WaitTx;
            return Ladder::WAIT;
        case State::WaitTx:
            if (!DbgUart::txIdle()) {
                return Ladder::WAIT;
            }
            switchToPll();
            s_state = State::Done;
            return Ladder::WAIT;   /* next pass reads SWS back */
        case State::Done:
            break;
        default:
            Fmt::format(detail, n, "not started");
            return Ladder::FAIL;
    }
    const bool hse = (RCC->CTLR & RCC_HSERDY) != 0u;
    if (!onPll() || !hse) {
        Fmt::format(detail, n, "SWS %lu, HSE %s", (unsigned long)((RCC->CFGR0 & RCC_SWS) >> 2), hse ? "ready" : "off");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "HSE 25 MHz x%u = %lu MHz", (unsigned)CFG_PLL_MUL, (unsigned long)(CFG_HCLK_HZ / 1000000u));
    return Ladder::OK;
}

void Clock::task()
{
    if (s_onPll && !s_hseLost && (RCC->CTLR & RCC_HSERDY) == 0u) {
        s_hseLost = true;
        Fault::raise(FAULT_HSE_LOST, (uint16_t)(millis() / 1000u));
    }
}

uint32_t Clock::hclkHz() { return s_onPll ? CFG_HCLK_HZ : CFG_HSI_HZ; }
uint32_t Clock::pclk1Hz() { return s_onPll ? CFG_HCLK_HZ / CFG_PCLK1_DIV : CFG_HSI_HZ; }
uint32_t Clock::pclk2Hz() { return s_onPll ? CFG_HCLK_HZ / CFG_PCLK2_DIV : CFG_HSI_HZ; }

PA_COLD static void cmdClock(uint8_t, char **)
{
    Debug::printf("  SYSCLK %lu Hz  PCLK1 %lu  PCLK2 %lu  HSE %s  PLL %s  tick polled %lu\r\n",
                  (unsigned long)Clock::hclkHz(), (unsigned long)Clock::pclk1Hz(), (unsigned long)Clock::pclk2Hz(),
                  (RCC->CTLR & RCC_HSERDY) ? "ready" : "off", (RCC->CTLR & RCC_PLLRDY) ? "locked" : "off",
                  (unsigned long)tickPolled());
}

PA_COLD_DATA const Console::Cmd Clock::cmds[] = {
    {"clock", "clock tree and tick", cmdClock},
};
const uint8_t Clock::kCmdCount = sizeof(Clock::cmds) / sizeof(Clock::cmds[0]);
