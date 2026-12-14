#include "board/Clock.h"

#include <stdio.h>

#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"

Ladder::Status Clock::verify(char *detail, size_t n)
{
    RCC_ClocksTypeDef c;
    RCC_GetClocksFreq(&c);
    const bool hse  = (RCC->CTLR & RCC_HSERDY) != 0u;
    const bool pll  = (RCC->CTLR & RCC_PLLRDY) != 0u;
    const bool sws  = (RCC->CFGR0 & RCC_SWS) == 0x08u;     /* SYSCLK from the PLL */
    const bool tick = (SysTick0->CTLR & 3u) == 3u;

    /* Tick interrupt: since power-up the interrupt should have taken every tick, so millis() counted at most
     * one itself (a tick that came due inside an interrupts-off read). No wait: the uptime is the window. */
    const uint32_t polled = tickPolled();
    const uint32_t up     = millis();

    char sys[CFG_FIXED_WIDTH], core[CFG_FIXED_WIDTH];
    Debug::fixed(sys, sizeof(sys), (int32_t)(c.SYSCLK_Frequency / 1000u), 3);   /* MHz */
    Debug::fixed(core, sizeof(core), (int32_t)(SystemCoreClock / 1000u), 3);

    if (!hse || !pll || !sws || !tick) {
        snprintf(detail, n, "HSE %s PLL %s src %s tick %s  SYS %s MHz", hse ? "ok" : "DOWN", pll ? "ok" : "DOWN",
                 sws ? "pll" : "NOT PLL", tick ? "ok" : "OFF", sys);
        return hse ? Ladder::FAIL : Ladder::WARN;            /* no HSE: still running on HSI */
    }
    if (c.SYSCLK_Frequency != CFG_SYSCLK_HZ || SystemCoreClock != CFG_V3F_HCLK_HZ) {
        snprintf(detail, n, "SYS %s MHz, V3F %s MHz, want %lu and %lu", sys, core,
                 (unsigned long)(CFG_SYSCLK_HZ / 1000000u), (unsigned long)(CFG_V3F_HCLK_HZ / 1000000u));
        return Ladder::WARN;
    }
    if (polled > 1u) {
        snprintf(detail, n, "tick interrupt not taken (%lu of %lu ms counted by polling)", (unsigned long)polled,
                 (unsigned long)up);
        return Ladder::WARN;
    }
    snprintf(detail, n, "HSE 25 MHz  SYS %s MHz  V3F %s MHz", sys, core);
    return Ladder::OK;
}
