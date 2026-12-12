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
    snprintf(detail, n, "HSE 25 MHz  SYS %s MHz  V3F %s MHz", sys, core);
    return Ladder::OK;
}
