/*
 * Dma_v203.h - DMA1 channel helpers (CH32V20x_D6: 8 channels, fixed request map, RM Table 11-5).
 *
 * Allocation lives in board_config.h. Register level: a transfer is restarted by writing CNTR / MADDR with
 * the channel off, then EN.
 */
#pragma once

#include <stdint.h>

#include <ch32v20x.h>

namespace Dma {

inline DMA_Channel_TypeDef *ch(uint8_t n)
{
    static DMA_Channel_TypeDef *const kCh[8] = {DMA1_Channel1, DMA1_Channel2, DMA1_Channel3, DMA1_Channel4,
                                               DMA1_Channel5, DMA1_Channel6, DMA1_Channel7, DMA1_Channel8};
    return kCh[(n - 1u) & 7u];
}

/* INTFR / INTFCR: 4 bits per channel, GIF TCIF HTIF TEIF from bit 0. */
inline uint32_t tcif(uint8_t n) { return 2u << ((n - 1u) * 4u); }
inline uint32_t all(uint8_t n)  { return 15u << ((n - 1u) * 4u); }

/* CFGR bits (RM 11.4): EN 0, TCIE 1, DIR 4 (1 = memory to peripheral), CIRC 5, MINC 7, PL 12-13. Byte sizes. */
constexpr uint32_t kEn   = 1u << 0;
constexpr uint32_t kTcie = 1u << 1;
constexpr uint32_t kDir  = 1u << 4;
constexpr uint32_t kCirc = 1u << 5;
constexpr uint32_t kMinc = 1u << 7;
constexpr uint32_t kPlLow = 0u << 12, kPlMedium = 1u << 12, kPlHigh = 2u << 12;

/** Program a byte channel to or from one peripheral register. Channel left disabled. */
inline void setup(uint8_t n, volatile void *periph, bool toPeriph, bool circular, uint32_t priority, bool tcIrq)
{
    DMA_Channel_TypeDef *c = ch(n);
    c->CFGR  = 0u;
    c->PADDR = (uint32_t)(uintptr_t)periph;
    c->CFGR  = kMinc | priority | (toPeriph ? kDir : 0u) | (circular ? kCirc : 0u) | (tcIrq ? kTcie : 0u);
}

/** Restart a configured channel on a new buffer. */
inline void go(uint8_t n, const volatile void *mem, uint16_t count)
{
    DMA_Channel_TypeDef *c = ch(n);
    c->CFGR &= ~kEn;
    DMA1->INTFCR = all(n);
    c->MADDR     = (uint32_t)(uintptr_t)mem;
    c->CNTR      = count;
    c->CFGR |= kEn;
}

inline void stop(uint8_t n) { ch(n)->CFGR &= ~kEn; }

}  // namespace Dma
