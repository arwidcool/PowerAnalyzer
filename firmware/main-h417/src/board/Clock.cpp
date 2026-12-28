#include "board/Clock.h"
#include "system/Fmt.h"


#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "pa_cold.h"

PA_COLD Ladder::Status Clock::verify(char *detail, size_t n)
{
    SystemAndCoreClockUpdate();   /* SystemClock, HCLKClock and SystemCoreClock from the registers, as RCC_GetClocksFreq() */
    const bool hse  = (RCC->CTLR & RCC_HSERDY) != 0u;
    const bool pll  = (RCC->CTLR & RCC_PLLRDY) != 0u;
    const bool sws  = (RCC->CFGR0 & RCC_SWS) == 0x08u;     /* SYSCLK from the PLL */
    const bool tick = (SysTick0->CTLR & 3u) == 3u;

    /* Tick interrupt: since power-up the interrupt should have taken every tick, so millis() counted at most
     * one itself (a tick that came due inside an interrupts-off read). No wait: the uptime is the window. */
    const uint32_t polled = tickPolled();
    const uint32_t up     = millis();

    char sys[CFG_FIXED_WIDTH], core[CFG_FIXED_WIDTH], bus[CFG_FIXED_WIDTH];
    Debug::fixed(sys, sizeof(sys), (int32_t)(SystemClock / 1000u), 3);   /* MHz */
    Debug::fixed(core, sizeof(core), (int32_t)(SystemCoreClock / 1000u), 3);    /* this core: V5F */
    Debug::fixed(bus, sizeof(bus), (int32_t)(HCLKClock / 1000u), 3);     /* HCLK: bus, peripherals, V3F */

    if (!hse || !pll || !sws || !tick) {
        Fmt::format(detail, n, "HSE %s PLL %s src %s tick %s  SYS %s MHz", hse ? "ok" : "DOWN", pll ? "ok" : "DOWN",
                 sws ? "pll" : "NOT PLL", tick ? "ok" : "OFF", sys);
        return hse ? Ladder::FAIL : Ladder::WARN;            /* no HSE: still running on HSI */
    }
    /* Every peripheral constant (I2C, SPI, ADC, FMC, timers) is derived from CFG_HCLK_HZ: a different HCLK is a FAIL.
     * So is a flash clock other than HCLK / CFG_FLASH_DIV (RM 46.4.1 SCK_CFG: 01 = /2, 10 = /4). */
    const uint32_t sck = FLASH->ACTLR & 3u;
    if (sck != (CFG_FLASH_DIV == 4u ? 2u : 1u)) {
        Fmt::format(detail, n, "flash SCK_CFG %lu, want HCLK / %lu", (unsigned long)sck, (unsigned long)CFG_FLASH_DIV);
        return Ladder::FAIL;
    }
    if (SystemClock != CFG_SYSCLK_HZ || SystemCoreClock != CFG_V5F_HZ || HCLKClock != CFG_HCLK_HZ) {
        Fmt::format(detail, n, "SYS %s V5F %s HCLK %s MHz, want %lu %lu %lu", sys, core, bus,
                 (unsigned long)(CFG_SYSCLK_HZ / 1000000u), (unsigned long)(CFG_V5F_HZ / 1000000u),
                 (unsigned long)(CFG_HCLK_HZ / 1000000u));
        return Ladder::FAIL;
    }
    if (polled > 1u) {
        Fmt::format(detail, n, "tick interrupt not taken (%lu of %lu ms counted by polling)", (unsigned long)polled,
                 (unsigned long)up);
        return Ladder::WARN;
    }
    Fmt::format(detail, n, "HSE 25 MHz  SYS %s  V5F %s  HCLK %s MHz", sys, core, bus);
    return Ladder::OK;
}
