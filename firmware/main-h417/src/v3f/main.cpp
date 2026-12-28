/*
 * main.cpp - the V3F image: boot and display (owner 2026-12-14). V5F is the main core: src/v5f/main.cpp.
 *
 * V3F boots first, so it does what only the boot core can, then wakes V5F:
 *   1. SystemInit(): HSE + PLL, the clock tree of both cores (HCLK 200 MHz with PA_HCLK_200, busClock()). VIO18 LDO
 *      off before any pin (board/Vio).
 *   2. Every write to a shared read-modify-write register V3F will ever need: RCC enables, its pins (FSMC bus, TE,
 *      OE_BUF, TFT_RST, SD card), the TE EXTI line, its interrupt lines (TIM7, DMA2 ch1, SDMMC). After the wake
 *      V3F writes only its own peripherals and atomic set/clear registers (DATA/DUAL_CORE.md).
 *   3. Mailbox cleared, magic set, V5F woken at Core_V5F_StartAddr.
 *   4. Display loop: panel init, fonts from the SD card, the live home screen. It sleeps in WFI between passes and
 *      wakes on its 1 ms tick (TIM7), the LCD DMA or the SDMMC: no pass ever spins on shared SRAM.
 * A hard fault parks this core with the display beat stopped: V5F raises FAULT_V3F_LOST and keeps running.
 */
#include <string.h>

#include "board/Vio.h"
#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "v3f/Panel.h"
#include "v3f/Play.h"
#include "v3f/SdCard.h"
#include "v3f/SdFonts.h"
#include "v3f/SdIo.h"
#include "v3f/SdFile.h"
#include "v3f/SdTest.h"
#include "v3f/SdSpill.h"
#include "v3f/Tick_v3f.h"

#include "board_config.h"
#include "reset_rule.h"

extern "C" void __libc_init_array(void);

extern "C" void HardFault_Handler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void HardFault_Handler(void)
{
    __disable_irq();
    g_mailbox.disp.magic = 0u;   /* V5F sees the display core gone */
    for (;;) {
        __WFI();                 /* parked: the reset belongs to V5F, the main core */
    }
}

static_assert(CFG_HCLK_HZ <= CFG_HCLK_MAX_HZ, "HCLK over the DS Table 3-2 maximum");
static_assert(CFG_HCLK_HZ / CFG_FLASH_DIV <= CFG_FLASH_MAX_HZ, "flash clock over RM 46.4.1 SCK_CFG");
static_assert(CFG_FPRE_DIV == 2u || CFG_FPRE_DIV == 4u, "FPRE: SDK preset 4 or 2");

/* PA_HCLK_200: the SDK has no 400/200 SystemInit, so V3F moves FPRE from 4 to 2 after it, before V5F wakes and
 * before any peripheral starts. Flash to HCLK / 4 first (RM 46.4.1), then the bus. Same order as the S0 soak [V].
 * Only on the PLL: with HSE down SystemInit stays on HSI and Clock::verify reports it. */
static void busClock()
{
#if PA_HCLK_200
    if ((RCC->CFGR0 & RCC_SWS) == RCC_SWS_PLL) {
        /* Core voltage first: DS Table 3-2 allows HCLK 200 MHz only at LDO_VDDK 101 (160 MHz at 011) */
        volatile uint32_t *const sys = (volatile uint32_t *)CFG_SYS_CFGR0_ADDR;
        *sys = (*sys & ~CFG_LDO_VDDK_MASK) | CFG_LDO_VDDK_PERF;
        FLASH->ACTLR = (FLASH->ACTLR & ~3u) | FLASH_ACTLR_LATENCY_HCLK_DIV4;
        RCC->CFGR0   = (RCC->CFGR0 & ~RCC_FPRE) | RCC_FPRE_DIV2;
    }
#endif
}

/* The end of the clip ring goes to the sample stream while no clip plays (net/Services). The panel file, the card test
 * and the upload pages lie before it. */
void lendRing()
{
    constexpr uint32_t kRing = CFG_PLAY_PIECES * CFG_PLAY_PIECE_BLOCKS * 512u;
    static_assert(CFG_PANEL_IMG_MAX + 512u <= kRing - CFG_NET_LOAN, "the panel file and the loan");
    const uint32_t at = (uint32_t)(uintptr_t)Play::ring() + kRing - CFG_NET_LOAN;
    SharedDisp    &d  = g_mailbox.disp;
    d.net_ring        = Play::ringFree() && SdIo::ringEnd() <= at ? at : 0u;
#if PA_TEST_SCREENS
    const bool test = SdTest::running();
#else
    const bool test = false;
#endif
    SdSpill::lend(Play::ringFree() && !SdIo::wantsRing() && !SdFile::held() && !test);   /* with the fence */
    Play::hold(d.net_ring != 0u || g_mailbox.live.ring_used != 0u || SdSpill::used());
}

int main(void)
{
    /* C++ global constructors. WCH's startup is C only and never calls this (AGENTS.md). */
    __libc_init_array();

    SystemInit();
    busClock();
    SystemAndCoreClockUpdate();
    /* Read before V5F wakes: its Hal::resetCause() clears the flags. A power-up, not a crash or watchdog restart. */
    const bool powerOn = ResetRule::cause(RCC->RSTSCKR) == ResetRule::PowerOn;
    Vio::begin();   /* I/O LDO off before any pin is configured (board/Vio.h) */

    memset((void *)&g_mailbox, 0, sizeof(g_mailbox));   /* NOLOAD: whatever the last run left */
    Tick::begin();
    Panel::pinsBeforeWake();
    SdCard::pinsBeforeWake();

    g_mailbox.v3f_wake_ms = millis();
    mboxFence();
    g_mailbox.magic = CFG_MBOX_MAGIC;
    mboxFence();
    NVIC_WakeUp_V5F(Core_V5F_StartAddr);

    Panel::start(powerOn);
    SdFonts::begin();
    SdIo::begin();
    SdSpill::begin();
    g_mailbox.disp.magic = CFG_MBOX_MAGIC;

    for (;;) {
        lendRing();
        Panel::task();
        SdFonts::task();
        SdFile::task();
        SdIo::task();
        SdSpill::task();
#if PA_TEST_SCREENS
        SdTest::task();
#endif
        SharedDisp &d = g_mailbox.disp;
        d.sd          = (uint8_t)SdCard::state();
        d.sd_errors   = (uint16_t)SdCard::errors();
        d.beat        = millis();
        __WFI();
    }
}
