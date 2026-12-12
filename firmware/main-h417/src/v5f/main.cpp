/*
 * main.cpp - the V5F image. Held in reset until V3F wakes it (board/Cores.cpp).
 *
 * M1/M2: says it is alive through the shared mailbox and counts a heartbeat. Measurement and control
 * (source chain, ADC, ranges) land here from M4. It touches no pin and no clock: V3F owns both.
 */
#include <ch32h417.h>

#include "board_config.h"
#include "shared_mailbox.hpp"

int main(void)
{
    SystemAndCoreClockUpdate();

    /* A mailbox V3F did not set up (wrong image pair, cold RAM) is left alone. */
    while (g_mailbox.magic != CFG_MBOX_MAGIC) {}

    g_mailbox.v5f_hclk_hz = SystemCoreClock;
    g_mailbox.v5f_ready   = CFG_MBOX_MAGIC;

    for (;;) {
        g_mailbox.v5f_beat = g_mailbox.v5f_beat + 1u;
        for (volatile uint32_t i = 0; i < 1000u; i++) {}
    }
}
