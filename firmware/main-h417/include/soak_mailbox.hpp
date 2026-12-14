/*
 * soak_mailbox.hpp - the soak test's cross-core mailbox (envs test_soak / test_soak_v5f only).
 * Same fixed .mailbox section as the main firmware: 256 B at 0x2017FF00, one writer per field
 * except the atomic counter and the lock-protected pair.
 */
#pragma once

#include <stdint.h>

constexpr uint32_t kSoakMagic  = 0x534F414Bu;   /* "SOAK" */
constexpr uint32_t kRingSlots  = 8u;
constexpr uint32_t kSlotWords  = 256u;
constexpr uint32_t kV5fShWords = 8192u;         /* V5F's 32 KB test area in shared SRAM */

enum : uint32_t { kCmdIdle = 0u, kCmdRun = 1u, kCmdStop = 2u };

struct SoakMailbox {
    /* V3F writes */
    volatile uint32_t magic;
    volatile uint32_t cmd;
    volatile uint32_t ring_addr;      /* kRingSlots x kSlotWords words in shared SRAM */
    volatile uint32_t v5f_sh_addr;    /* kV5fShWords words in shared SRAM for V5F's RAM test */
    volatile uint32_t ring_tail;      /* slots consumed by V3F */

    /* V5F writes */
    volatile uint32_t v5f_ready;
    volatile uint32_t v5f_hz;
    volatile uint32_t v5f_beat;
    volatile uint32_t v5f_passes;
    volatile uint32_t v5f_err_crc;
    volatile uint32_t v5f_err_ram;
    volatile uint32_t v5f_err_shram;
    volatile uint32_t v5f_err_math;
    volatile uint32_t v5f_err_lock;
    volatile uint32_t v5f_atomic_adds;
    volatile uint32_t v5f_lock_takes;
    volatile uint32_t ring_head;      /* slots produced by V5F */
    volatile uint32_t v5f_stopped;
    volatile uint32_t v5f_fault;      /* kSoakMagic once V5F took a fault */
    volatile uint32_t v5f_mcause;
    volatile uint32_t v5f_mepc;
    volatile uint32_t v5f_mtval;

    /* both cores */
    volatile uint32_t atomic_total;   /* amoadd from both cores */
    volatile uint32_t lock;           /* amoswap spinlock */
    volatile uint32_t pair_a;         /* changed together under the lock: always equal */
    volatile uint32_t pair_b;

    volatile uint32_t v5f_stage;      /* V5F startup progress, printed by V3F while it waits */
    volatile uint32_t v5f_x_hi;       /* math(): bits of x at the last step written */
    volatile uint32_t v5f_x_lo;
};

extern SoakMailbox g_soak;

/* Pause between polls of shared SRAM. A core spinning on a shared-SRAM word with no pause
 * starves the other core's code fetch and the debugger (2026-12-13: V5F polling cmd froze V3F). */
inline void soakPollPause()
{
    for (int i = 0; i < 32; i++) __asm volatile("nop");
}

inline void soakLock(volatile uint32_t *l)
{
    while (__atomic_exchange_n(l, 1u, __ATOMIC_ACQUIRE) != 0u) soakPollPause();
}
inline void soakUnlock(volatile uint32_t *l) { __atomic_store_n(l, 0u, __ATOMIC_RELEASE); }

/* Shared reference math, so both cores check the same answers. */
inline uint32_t soakCrc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

inline uint32_t soakSlotWord(uint32_t seq, uint32_t i) { return (seq * 0x9E3779B9u) ^ (i * 0x85EBCA6Bu) ^ i; }
