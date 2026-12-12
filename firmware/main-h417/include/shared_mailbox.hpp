/*
 * shared_mailbox.hpp - the one struct both cores see.
 *
 * Both linker scripts put MAILBOX at 0x2017FF00 (shared SRAM, NOLOAD), so g_mailbox (src/shared/mailbox.cpp)
 * is the same bytes in the V3F and the V5F image. One writer per field: no lock needed for 32-bit words.
 * [HW] not yet seen working on the board.
 */
#pragma once

#include <stdint.h>

struct SharedMailbox {
    /* written by V3F before the wake */
    volatile uint32_t magic;        /* CFG_MBOX_MAGIC: V5F refuses a mailbox it does not know */
    volatile uint32_t v3f_wake_ms;

    /* written by V5F */
    volatile uint32_t v5f_ready;    /* = magic once V5F runs */
    volatile uint32_t v5f_hclk_hz;  /* its SystemCoreClock */
    volatile uint32_t v5f_beat;     /* counts up while V5F runs */
};

extern SharedMailbox g_mailbox;
