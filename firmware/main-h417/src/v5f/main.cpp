/*
 * main.cpp - the V5F image. Held in reset until V3F wakes it (board/Cores.cpp).
 *
 * Sleeps in WFI and works on interrupts only. TIM7 (set up by V3F before the wake: V3F owns RCC and the timers'
 * clocks) interrupts it every 1 ms and it counts the heartbeat in the shared mailbox. One write per tick:
 * nothing polls or hammers shared SRAM, which starves V3F (memory h417-shared-sram-spin-starves).
 * Measurement and control (source chain, ADC, ranges) land here from M4, on their own DMA interrupts.
 */
#include <ch32h417.h>

#include "board_config.h"
#include "shared_mailbox.hpp"

extern "C" void TIM7_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void TIM7_IRQHandler(void)
{
    TIM7->INTFR = (uint16_t)~TIM_IT_Update;   /* write-0-to-clear, no read-modify-write */
    g_mailbox.v5f_beat = g_mailbox.v5f_beat + 1u;
}

int main(void)
{
    SystemAndCoreClockUpdate();

    /* A mailbox V3F did not set up (wrong image pair, cold RAM): sleep for good, touch nothing. */
    if (g_mailbox.magic != CFG_MBOX_MAGIC) {
        for (;;) {
            __WFI();
        }
    }

    g_mailbox.v5f_hclk_hz = SystemCoreClock;
    g_mailbox.v5f_ready   = CFG_MBOX_MAGIC;
    NVIC_EnableIRQ(TIM7_IRQn);   /* enabling it here gives the line to V5F (RM 4.7, PFIC_IALLOCR) */

    for (;;) {
        __WFI();
    }
}
