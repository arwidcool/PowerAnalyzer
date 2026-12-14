/*
 * main.cpp - the V3F image: boot and display (owner 2026-12-14). V5F is the main core: src/v5f/main.cpp.
 *
 * V3F boots first, so it does what only the boot core can, then wakes V5F:
 *   1. SystemInit(): HSE + PLL, the clock tree of both cores. VIO18 LDO off before any pin (board/Vio).
 *   2. Every write to a shared read-modify-write register V3F will ever need: RCC enables, its pins (FSMC bus, TE,
 *      OE_BUF, TFT_RST, SD card), the TE EXTI line, its interrupt lines (TIM7, DMA1 ch7, SDMMC). After the wake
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
#include "v3f/SdCard.h"
#include "v3f/SdFonts.h"
#include "v3f/Tick_v3f.h"

#include "board_config.h"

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

int main(void)
{
    /* C++ global constructors. WCH's startup is C only and never calls this (AGENTS.md). */
    __libc_init_array();

    SystemInit();
    SystemAndCoreClockUpdate();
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

    Panel::start();
    SdFonts::begin();
    g_mailbox.disp.magic = CFG_MBOX_MAGIC;

    for (;;) {
        Panel::task();
        SdFonts::task();
        SharedDisp &d = g_mailbox.disp;
        d.sd          = (uint8_t)SdCard::state();
        d.sd_errors   = (uint16_t)SdCard::errors();
        d.beat        = millis();
        __WFI();
    }
}
