/*
 * Dma2_h417.h - DMA2 channel helpers for the V5F (RM chapter 10). DMA2 channel n is fed by DMAMUX channel 8 + n.
 * DMA1 is full (console, SPI2, I2C4, acquisition); DMA2 ch1 is the display (V3F). V5F uses ch2 and up.
 */
#pragma once

#include <stdint.h>

#include <ch32h417.h>

namespace Dma2 {

inline DMA_Channel_TypeDef *ch(uint8_t n)
{
    static DMA_Channel_TypeDef *const kCh[8] = {DMA2_Channel1, DMA2_Channel2, DMA2_Channel3, DMA2_Channel4,
                                               DMA2_Channel5, DMA2_Channel6, DMA2_Channel7, DMA2_Channel8};
    return kCh[(n - 1u) & 7u];
}
inline uint32_t tcif(uint8_t n) { return 2u << ((n - 1u) * 4u); }
inline uint32_t all(uint8_t n) { return 15u << ((n - 1u) * 4u); }

/** Route the request, program the channel (size 1, 2 or 4 bytes on both sides, memory increments). Left disabled. */
void setup(uint8_t n, uint32_t request, volatile void *periph, bool toPeriph, bool circular, uint8_t size,
           uint32_t priority);

inline void go(uint8_t n, const volatile void *mem, uint16_t count)
{
    DMA_Channel_TypeDef *c = ch(n);
    c->CFGR &= ~DMA_CFGR1_EN;
    DMA2->INTFCR = all(n);
    c->MADDR     = (uint32_t)(uintptr_t)mem;
    c->CNTR      = count;
    c->CFGR |= DMA_CFGR1_EN;
}

inline void stop(uint8_t n) { ch(n)->CFGR &= ~DMA_CFGR1_EN; }

}  // namespace Dma2
