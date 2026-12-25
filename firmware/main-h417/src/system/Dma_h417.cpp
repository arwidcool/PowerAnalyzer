#if defined(CH32H417) && defined(Core_V5F)

#include "pa_cold.h"
#include "system/Dma_h417.h"
#include "pa_cold.h"

namespace Dma {

PA_COLD void setup(uint8_t n, uint32_t request, volatile void *periph, bool toPeriph, bool circular, uint32_t priority,
           bool tcIrq)
{
    RCC_HBPeriphClockCmd(RCC_HBPeriph_DMA1, ENABLE);
    DMA_Channel_TypeDef *c = ch(n);
    DMA_DeInit(c);
    DMA_InitTypeDef d;
    DMA_StructInit(&d);
    d.DMA_PeripheralBaseAddr = (uint32_t)(uintptr_t)periph;
    d.DMA_Memory0BaseAddr    = 0u;
    d.DMA_DIR                = toPeriph ? DMA_DIR_PeripheralDST : DMA_DIR_PeripheralSRC;
    d.DMA_BufferSize         = 0u;
    d.DMA_PeripheralInc      = DMA_PeripheralInc_Disable;
    d.DMA_MemoryInc          = DMA_MemoryInc_Enable;
    d.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
    d.DMA_MemoryDataSize     = DMA_MemoryDataSize_Byte;
    d.DMA_Mode               = circular ? DMA_Mode_Circular : DMA_Mode_Normal;
    d.DMA_Priority           = priority;
    d.DMA_M2M                = DMA_M2M_Disable;
    DMA_Init(c, &d);
    DMA_MuxChannelConfig((uint8_t)(n - 1u), request);   /* SDK: mux channel is 0-based, request 1-based */
    DMA1->INTFCR = all(n);
    if (tcIrq) {
        c->CFGR |= DMA_CFGR1_TCIE;
        NVIC_EnableIRQ(irq(n));
    }
}

}  // namespace Dma

#endif
