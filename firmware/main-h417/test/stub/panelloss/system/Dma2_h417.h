/* PC stand-in for system/Dma2_h417.h (test/panelloss_test.cpp): what is sent goes to the panel of the test */
#pragma once
#include <stdint.h>
struct DMA_Channel_TypeDef { uint32_t CFGR, CNTR; };
struct DMA_Regs { uint32_t INTFR, INTFCR; };
extern DMA_Regs g_dma2;
#define DMA2 (&g_dma2)
#define DMA_CFGR1_EN 1u
#define DMA_Priority_Low 0u
#define DMA_Priority_Medium 1u
namespace Dma2 {
DMA_Channel_TypeDef *ch(uint8_t n);
inline uint32_t tcif(uint8_t) { return 2u; }
inline uint32_t all(uint8_t) { return 15u; }
inline void setup(uint8_t, uint32_t, volatile void *, bool, bool, uint8_t, uint32_t) {}
void go(uint8_t n, const volatile void *mem, uint16_t count);
}  // namespace Dma2
