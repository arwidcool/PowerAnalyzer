#if defined(CH32H417) && defined(Core_V5F)

#include "system/Dma2_h417.h"

#include "pa_cold.h"

namespace Dma2 {

PA_COLD void setup(uint8_t n, uint32_t request, volatile void *periph, bool toPeriph, bool circular, uint8_t size,
                   uint32_t priority)
{
    if ((RCC->HBPCENR & RCC_HBPeriph_DMA2) == 0u) {   /* V3F switched it on before the wake: never a second write */
        RCC_HBPeriphClockCmd(RCC_HBPeriph_DMA2, ENABLE);
    }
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
    d.DMA_PeripheralDataSize = size == 4u ? DMA_PeripheralDataSize_Word
                               : size == 2u ? DMA_PeripheralDataSize_HalfWord : DMA_PeripheralDataSize_Byte;
    d.DMA_MemoryDataSize     = size == 4u ? DMA_MemoryDataSize_Word
                               : size == 2u ? DMA_MemoryDataSize_HalfWord : DMA_MemoryDataSize_Byte;
    d.DMA_Mode               = circular ? DMA_Mode_Circular : DMA_Mode_Normal;
    d.DMA_Priority           = priority;
    d.DMA_M2M                = DMA_M2M_Disable;
    DMA_Init(c, &d);
    DMA_MuxChannelConfig((uint8_t)(8u + n - 1u), request);   /* SDK: mux channel 0-based, request 1-based */
    DMA2->INTFCR = all(n);
}

}  // namespace Dma2

#endif
