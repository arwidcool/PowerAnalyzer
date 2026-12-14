/*
 * soak_v5f.cpp - V5F half of the dual-core soak (env test_soak_v5f, flashed by test_soak).
 *
 * Loops as fast as it can until V3F says stop. Every pass checks its answers against references it
 * computed first, before the load started:
 *   CRC32 of 8 KB, a 24x24 integer matrix product, a double-precision libm series (sin, exp, sqrt),
 *   64 KB walking patterns in its own DTCM, 32 KB in shared SRAM (contends with V3F and DMA),
 *   500 atomic adds to a counter V3F also adds to, 50 takes of a spinlock shared with V3F,
 *   and produces blocks into a ring that V3F checks.
 * It touches no pin, no clock and no interrupt.
 */
#include <ch32h417.h>
#include <math.h>
#include <string.h>

#include "soak_mailbox.hpp"

namespace {

constexpr uint32_t kCrcLen = 8192u;
constexpr uint32_t kN      = 24u;
constexpr uint32_t kWords  = 16384u;

uint8_t  s_crcBlock[kCrcLen];
uint32_t s_ram[kWords];
int32_t  s_a[kN][kN], s_b[kN][kN], s_c[kN][kN];
uint32_t s_crcRef, s_matRef, s_mathRef;
volatile uint32_t s_seed = 7u;

void fillCrcBlock()
{
    uint32_t r = 0xBADC0DEu;
    for (uint32_t i = 0; i < kCrcLen; i++) {
        r = r * 1664525u + 1013904223u;
        s_crcBlock[i] = (uint8_t)(r >> 24);
    }
}

__attribute__((noinline)) uint32_t matrix()
{
    for (uint32_t i = 0; i < kN; i++)
        for (uint32_t j = 0; j < kN; j++) {
            s_a[i][j] = (int32_t)(i * 31u + j * 7u) - 300;
            s_b[i][j] = (int32_t)(j * 13u + i * 5u) - 200;
        }
    uint32_t sum = 0;
    for (uint32_t i = 0; i < kN; i++)
        for (uint32_t j = 0; j < kN; j++) {
            int32_t acc = 0;
            for (uint32_t k = 0; k < kN; k++) acc += s_a[i][k] * s_b[k][j];
            s_c[i][j] = acc;
            sum = (sum << 1 | sum >> 31) ^ (uint32_t)acc;
        }
    return sum;
}

__attribute__((noinline)) uint32_t math(uint32_t seed)
{
    double x = 0.5 + (double)(seed & 0xFu) * 0.01;
    for (uint32_t i = 1; i <= 200u; i++) {
        x = sin(x) * 0.7 + exp(-x * 0.1) + sqrt((double)i) * 1e-3;
        if (g_soak.v5f_ready != kSoakMagic) {
            uint64_t xb;
            memcpy(&xb, &x, sizeof(xb));
            g_soak.v5f_x_hi  = (uint32_t)(xb >> 32);
            g_soak.v5f_x_lo  = (uint32_t)xb;
            g_soak.v5f_stage = 1000u + i;
        }
    }
    uint64_t b;
    memcpy(&b, &x, sizeof(b));
    return (uint32_t)(b ^ (b >> 32));
}

uint32_t ramTest(volatile uint32_t *p, uint32_t n, uint32_t k)
{
    uint32_t err = 0;
    for (uint32_t i = 0; i < n; i++) p[i] = (i * k) ^ 0x5A5A5A5Au;
    for (uint32_t i = 0; i < n; i++) err += (p[i] != ((i * k) ^ 0x5A5A5A5Au));
    for (uint32_t i = 0; i < n; i++) p[i] = ~(i * k);
    for (uint32_t i = 0; i < n; i++) err += (p[i] != ~(i * k));
    return err;
}

void produce()
{
    volatile uint32_t *ring = reinterpret_cast<volatile uint32_t *>(g_soak.ring_addr);
    while (g_soak.ring_head - g_soak.ring_tail < kRingSlots) {
        const uint32_t seq = g_soak.ring_head;
        volatile uint32_t *slot = ring + (seq % kRingSlots) * kSlotWords;
        for (uint32_t i = 0; i < kSlotWords; i++) slot[i] = soakSlotWord(seq, i);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        g_soak.ring_head = seq + 1u;
    }
}

}  // namespace

/* Any V5F trap: record it for V3F to print, then stop here. */
extern "C" void HardFault_Handler(void) __attribute__((interrupt));
extern "C" void HardFault_Handler(void)
{
    uint32_t c, e, t;
    __asm volatile("csrr %0, mcause" : "=r"(c));
    __asm volatile("csrr %0, mepc" : "=r"(e));
    __asm volatile("csrr %0, mtval" : "=r"(t));
    g_soak.v5f_mcause = c;
    g_soak.v5f_mepc   = e;
    g_soak.v5f_mtval  = t;
    g_soak.v5f_fault  = kSoakMagic;
    for (;;) {}
}

int main(void)
{
    g_soak.v5f_stage = 1u;            /* main reached: startup copy and .bss clear done */
    SystemAndCoreClockUpdate();
    g_soak.v5f_stage = 2u;
    while (g_soak.magic != kSoakMagic) soakPollPause();
    g_soak.v5f_stage = 3u;

    fillCrcBlock();
    g_soak.v5f_stage = 4u;
    s_crcRef  = soakCrc32(s_crcBlock, kCrcLen);
    g_soak.v5f_stage = 5u;
    s_matRef  = matrix();
    g_soak.v5f_stage = 6u;
    {   /* bisect: which part of math() stops the chip */
        volatile double d = 1.25 + (double)(s_seed & 1u);
        d = d * 1.5 + 0.25;  g_soak.v5f_stage = 61u;
        d = d / 3.0;         g_soak.v5f_stage = 62u;
        d = sqrt(d);         g_soak.v5f_stage = 63u;
        d = exp(-d);         g_soak.v5f_stage = 64u;
        d = sin(d);          g_soak.v5f_stage = 65u;
    }
    s_mathRef = math(s_seed);
    g_soak.v5f_stage = 7u;

    g_soak.v5f_hz    = SystemCoreClock;
    g_soak.v5f_ready = kSoakMagic;
    while (g_soak.cmd != kCmdRun) soakPollPause();

    volatile uint32_t *sh = reinterpret_cast<volatile uint32_t *>(g_soak.v5f_sh_addr);
    uint32_t pass = 0;
    while (g_soak.cmd == kCmdRun) {
        const uint32_t k = 0x9E3779B9u * (pass + 1u);
        fillCrcBlock();
        if (soakCrc32(s_crcBlock, kCrcLen) != s_crcRef) g_soak.v5f_err_crc = g_soak.v5f_err_crc + 1u;
        if (matrix() != s_matRef || math(s_seed) != s_mathRef) g_soak.v5f_err_math = g_soak.v5f_err_math + 1u;
        produce();
        g_soak.v5f_err_ram   = g_soak.v5f_err_ram + ramTest(s_ram, kWords, k);
        g_soak.v5f_err_shram = g_soak.v5f_err_shram + ramTest(sh, kV5fShWords, k);
        produce();

        for (uint32_t i = 0; i < 500u; i++) __atomic_fetch_add(&g_soak.atomic_total, 1u, __ATOMIC_RELAXED);
        g_soak.v5f_atomic_adds = g_soak.v5f_atomic_adds + 500u;

        for (uint32_t i = 0; i < 50u; i++) {
            soakLock(&g_soak.lock);
            const uint32_t a = g_soak.pair_a;
            if (a != g_soak.pair_b) g_soak.v5f_err_lock = g_soak.v5f_err_lock + 1u;
            g_soak.pair_a = a + 1u;
            g_soak.pair_b = a + 1u;
            soakUnlock(&g_soak.lock);
        }
        g_soak.v5f_lock_takes = g_soak.v5f_lock_takes + 50u;

        g_soak.v5f_passes = ++pass;
        g_soak.v5f_beat   = g_soak.v5f_beat + 1u;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    g_soak.v5f_stopped = kSoakMagic;
    for (;;) { g_soak.v5f_beat = g_soak.v5f_beat + 1u; soakPollPause(); }
}
