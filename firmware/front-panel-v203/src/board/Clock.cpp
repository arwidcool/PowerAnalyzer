#include "board/Clock.h"

#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/DbgUart_v203.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Fmt.h"

static_assert(CFG_HCLK_HZ <= 144000000u, "V203 SYSCLK limit");
static_assert(CFG_HSI_PLL_MUL == 12u && CFG_HCLK_HSI_HZ / CFG_PCLK2_DIV % 1000000u == 0u, "RCC_PLLMULL12 in fallback(); link divider exact");
static_assert(CFG_PLL_MUL == 4u, "RCC_PLLMULL4 below: change both together");
static_assert(CFG_PCLK1_DIV == 2u && CFG_PCLK2_DIV == 1u, "RCC_PPRE1_DIV2 / RCC_PPRE2_DIV1 below: change both together");
static_assert((CFG_HCLK_HZ / CFG_PCLK2_DIV) % 1000000u == 0u, "PCLK2 a whole MHz: the 1 Mbaud link divider is exact");

namespace {

enum class State : uint8_t { Idle, WaitHse, WaitPll, WaitTx, Done, Failed };

State    s_state = State::Idle;
/* Crystal lost: task() runs the PLL from HSI, so the link, the LEDs and the sound keep their rates. */
enum class Fb : uint8_t { Idle, PllOff, PllLock, WaitTx, Done, Failed };
Fb            s_fb;
uint32_t      s_fbMs;
volatile uint32_t s_hclk = CFG_HSI_HZ;
volatile bool s_hseLost;   /* set by the NMI: the clock security system moved SYSCLK back to HSI */
bool          s_hseRaised;
uint32_t      s_t0;        /* millis() at HSEON */
uint32_t      s_hseMs;     /* HSE ready, ms after HSEON */

bool onPll() { return (RCC->CFGR0 & RCC_SWS) == RCC_SWS_PLL; }

/* The one switch to the PLL at hclk: dividers and SW in one store, then the console divider and the tick. Interrupts off, so nothing
 * runs at the new clock with an old divider. The PLL is locked and the console paused (DMA held, last bytes out) before this is called. */
void switchToPll(uint32_t hclk)
{
    uint32_t g;
    __asm volatile("csrr %0, 0x800" : "=r"(g));
    __disable_irq();
    const uint32_t c = RCC->CFGR0 & ~(RCC_SW | RCC_HPRE | RCC_PPRE1 | RCC_PPRE2);
    RCC->CFGR0       = c | RCC_HPRE_DIV1 | RCC_PPRE1_DIV2 | RCC_PPRE2_DIV1 | RCC_SW_PLL;
    DbgUart::rebaud(hclk / CFG_PCLK1_DIV);
    tickRetune(hclk);
    s_hclk = hclk;
    __asm volatile("csrw 0x800, %0" : : "r"(g));
}

void watchCrystal()
{
    RCC->CTLR |= RCC_CSSON;   /* RM clock security system: on an HSE failure the hardware falls back to HSI and raises the NMI below */
}

/* One step per pass. True when the clock is final: the modules take their dividers again. */
bool fallback()
{
    switch (s_fb) {
        case Fb::PllOff:
            RCC->CTLR &= ~(RCC_CSSON | RCC_PLLON | RCC_HSEON);
            if (RCC->CTLR & RCC_PLLRDY) {
                return false;
            }
            EXTEN->EXTEN_CTR |= EXTEN_PLL_HSI_PRE;   /* HSI undivided into the PLL; written with the PLL off (RM) */
            RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_PLLSRC | RCC_PLLXTPRE | RCC_PLLMULL)) | RCC_PLLMULL12;
            RCC->CTLR |= RCC_PLLON;
            s_fbMs = millis();
            s_fb   = Fb::PllLock;
            return false;
        case Fb::PllLock:
            if (RCC->CTLR & RCC_PLLRDY) {
                DbgUart::pauseTx();
                s_fb = Fb::WaitTx;
            } else if (millis() - s_fbMs > CFG_HSE_BUDGET_MS) {
                s_fb = Fb::Failed;   /* HSI 8 MHz it stays: no link, the panel's own jobs go on */
                return true;
            }
            return false;
        case Fb::WaitTx:
            if (!DbgUart::txPaused()) {
                return false;
            }
            switchToPll(CFG_HCLK_HSI_HZ);
            s_fb = Fb::Done;
            return true;
        default: return false;
    }
}

}  // namespace

/*
 * NMI_Handler - the clock security system (RM, RCC chapter): the crystal stopped, the hardware has already switched SYSCLK to
 * HSI and turned HSE and the PLL off. Bus dividers back to /1 so every clock is HSI 8 MHz, the console divider and the
 * tick follow, and task() logs the fault. Any other NMI is a fault: reset, as a HardFault.
 */
extern "C" void NMI_Handler(void) PA_IRQ;
extern "C" void NMI_Handler(void)
{
    if (RCC->INTR & RCC_CSSF) {
        RCC->INTR |= RCC_CSSC;
        RCC->CFGR0 &= ~(RCC_HPRE | RCC_PPRE1 | RCC_PPRE2);
        DbgUart::rebaud(CFG_HSI_HZ);
        tickRetune(CFG_HSI_HZ);
        s_hclk    = CFG_HSI_HZ;
        s_hseLost = true;
        return;
    }
    NVIC_SystemReset();
}

PA_COLD Ladder::Status Clock::begin()
{
    /* SystemInit() has put SYSCLK on HSI and turned HSE, the PLL and CSS off on every reset, warm or cold. */
    RCC->CTLR |= RCC_HSEON;
    s_t0    = millis();
    s_state = State::WaitHse;
    return Ladder::WAIT;
}

/* One step per call: polled once per pass by the ladder while it says WAIT. */
PA_COLD Ladder::Status Clock::verify(char *detail, size_t n)
{
    switch (s_state) {
        case State::WaitHse:
            if ((RCC->CTLR & RCC_HSERDY) == 0u) {
                if (millis() - s_t0 > CFG_HSE_BUDGET_MS) {
                    Fmt::format(detail, n, "HSE not ready after %u ms", (unsigned)CFG_HSE_BUDGET_MS);
                    s_state = State::Failed;
                    return Ladder::FAIL;
                }
                Fmt::format(detail, n, "waiting for HSE");
                return Ladder::WAIT;
            }
            s_hseMs = millis() - s_t0;
            /* PLL from HSE undivided, x4. The bus dividers stay as they are until the switch. */
            RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_PLLSRC | RCC_PLLXTPRE | RCC_PLLMULL)) | RCC_PLLSRC_HSE | RCC_PLLMULL4;
            RCC->CTLR |= RCC_PLLON;
            s_state = State::WaitPll;
            return Ladder::WAIT;
        case State::WaitPll:
            if ((RCC->CTLR & RCC_PLLRDY) == 0u) {
                if (millis() - s_t0 > CFG_HSE_BUDGET_MS) {
                    Fmt::format(detail, n, "PLL not locked after %u ms", (unsigned)CFG_HSE_BUDGET_MS);
                    s_state = State::Failed;
                    return Ladder::FAIL;
                }
                Fmt::format(detail, n, "waiting for PLL lock");
                return Ladder::WAIT;
            }
            DbgUart::pauseTx();
            s_state = State::WaitTx;
            return Ladder::WAIT;
        case State::WaitTx:
            if (!DbgUart::txPaused()) {
                Fmt::format(detail, n, "waiting for the console byte in flight");
                return Ladder::WAIT;
            }
            switchToPll(CFG_HCLK_HZ);
            watchCrystal();
            s_state = State::Done;
            return Ladder::WAIT;   /* next pass reads SWS back */
        case State::Done:
            break;
        default:
            Fmt::format(detail, n, "not started");
            return Ladder::FAIL;
    }
    if (s_hseLost) {
        Fmt::format(detail, n, "crystal lost, running on HSI at %lu MHz", (unsigned long)(s_hclk / 1000000u));
        return Ladder::FAIL;
    }
    const bool hse = (RCC->CTLR & RCC_HSERDY) != 0u;
    if (!onPll() || !hse) {
        Fmt::format(detail, n, "SWS %lu, HSE %s", (unsigned long)((RCC->CFGR0 & RCC_SWS) >> 2), hse ? "ready" : "off");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "HSE 25 MHz x%u = %lu MHz, HSE ready %lu ms", (unsigned)CFG_PLL_MUL, (unsigned long)(CFG_HCLK_HZ / 1000000u),
                (unsigned long)s_hseMs);
    return Ladder::OK;
}

bool Clock::task()
{
    if (s_hseLost && !s_hseRaised) {
        s_hseRaised = true;
        Fault::raise(FAULT_HSE_LOST, (uint16_t)(millis() / 1000u));
        s_fb = Fb::PllOff;
    }
    return fallback();
}

uint32_t Clock::hclkHz() { return s_hclk; }
uint32_t Clock::pclk1Hz() { return s_hclk == CFG_HSI_HZ ? s_hclk : s_hclk / CFG_PCLK1_DIV; }
uint32_t Clock::pclk2Hz() { return s_hclk == CFG_HSI_HZ ? s_hclk : s_hclk / CFG_PCLK2_DIV; }

PA_COLD static void cmdClock(uint8_t, char **)
{
    Debug::printf("  SYSCLK %lu Hz  PCLK1 %lu  PCLK2 %lu  HSE %s  PLL %s  CSS %s  tick polled %lu\r\n",
                  (unsigned long)Clock::hclkHz(), (unsigned long)Clock::pclk1Hz(), (unsigned long)Clock::pclk2Hz(),
                  (RCC->CTLR & RCC_HSERDY) ? "ready" : "off", (RCC->CTLR & RCC_PLLRDY) ? "locked" : "off", (RCC->CTLR & RCC_CSSON) ? "on" : "off",
                  (unsigned long)tickPolled());
}

PA_COLD_DATA const Console::Cmd Clock::cmds[] = {
    {"clock", "clock tree and tick", cmdClock},
};
const uint8_t Clock::kCmdCount = sizeof(Clock::cmds) / sizeof(Clock::cmds[0]);
