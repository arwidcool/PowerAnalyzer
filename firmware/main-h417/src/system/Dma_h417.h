/*
 * Dma_h417.h - DMA1 channel helpers for the V3F core (CH32H417 RM V1.7 chapter 10).
 *
 * DMA1 channel n is fed by DMAMUX channel n. Allocation and request numbers live in board_config.h.
 * Register-level: a transfer is restarted by writing CNTR / MADDR with the channel off, then EN.
 */
#pragma once

#include <stdint.h>

#include <ch32h417.h>

namespace Dma {

inline DMA_Channel_TypeDef *ch(uint8_t n)
{
    static DMA_Channel_TypeDef *const kCh[8] = {DMA1_Channel1, DMA1_Channel2, DMA1_Channel3, DMA1_Channel4,
                                               DMA1_Channel5, DMA1_Channel6, DMA1_Channel7, DMA1_Channel8};
    return kCh[(n - 1u) & 7u];
}

/* INTFR / INTFCR: 4 bits per channel, GIF TCIF HTIF TEIF from bit 0. */
inline uint32_t tcif(uint8_t n) { return 2u << ((n - 1u) * 4u); }
inline uint32_t teif(uint8_t n) { return 8u << ((n - 1u) * 4u); }
inline uint32_t all(uint8_t n)  { return 15u << ((n - 1u) * 4u); }

inline IRQn_Type irq(uint8_t n)
{
    static const IRQn_Type kIrq[8] = {DMA1_Channel1_IRQn, DMA1_Channel2_IRQn, DMA1_Channel3_IRQn,
                                      DMA1_Channel4_IRQn, DMA1_Channel5_IRQn, DMA1_Channel6_IRQn,
                                      DMA1_Channel7_IRQn, DMA1_Channel8_IRQn};
    return kIrq[(n - 1u) & 7u];
}

/** Clock on, route the request, program a byte channel. Channel left disabled. */
void setup(uint8_t n, uint32_t request, volatile void *periph, bool toPeriph, bool circular, uint32_t priority,
           bool tcIrq);

/** Restart a configured channel on a new buffer. */
inline void go(uint8_t n, const volatile void *mem, uint16_t count)
{
    DMA_Channel_TypeDef *c = ch(n);
    c->CFGR &= ~DMA_CFGR1_EN;
    DMA1->INTFCR = all(n);
    c->MADDR     = (uint32_t)(uintptr_t)mem;
    c->CNTR      = count;
    c->CFGR |= DMA_CFGR1_EN;
}

inline void stop(uint8_t n) { ch(n)->CFGR &= ~DMA_CFGR1_EN; }

}  // namespace Dma
