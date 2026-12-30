/* ch32v20x.h (stub) - the registers KeyLeds, Matrix, Link and Power use, in RAM, for test/leds_test.cpp. The ones the
 * hardware reacts to at once (DMA flag clear, DMA count, timer update) call the model. Bit values from the SDK header. */
#pragma once
#include <stdint.h>
struct GPIO_TypeDef { volatile uint32_t CFGLR, CFGHR, INDR, OUTDR, BSHR, BCR; };
struct SimIntfcr { void operator=(uint32_t v); };
struct SimSwev { void operator=(int v); };
struct SimCnt {   /* DMA count: a write is also the reload value */
    volatile uint32_t v, reload;
    void operator=(uint32_t x) { v = reload = x; }
    operator uint32_t() const { return v; }
};
struct DMA_TypeDef { volatile uint32_t INTFR; SimIntfcr INTFCR; };
struct DMA_Channel_TypeDef { volatile uint32_t CFGR; SimCnt CNTR; volatile uint32_t PADDR, MADDR; };
struct TIM_TypeDef {
    volatile uint16_t CTLR1, DMAINTENR, INTFR; SimSwev SWEVGR;
    volatile uint16_t CHCTLR1, CHCTLR2, CCER, CNT, PSC, ATRLR, RPTCR, CH1CVR, CH2CVR, CH3CVR, CH4CVR, BDTR;
};
struct USART_TypeDef { volatile uint16_t STATR, DATAR, BRR, CTLR1, CTLR2, CTLR3; };
struct BKP_TypeDef { volatile uint16_t DATAR3, DATAR4, DATAR5, DATAR6, DATAR7, DATAR8, DATAR9, DATAR10; };
struct AFIO_TypeDef { volatile uint32_t EXTICR[4]; };
struct SimW1c { volatile uint32_t v; operator uint32_t() const { return v; } void operator=(uint32_t x) { v = v & ~x; } };   /* a 1 written clears the flag, as on the chip */
struct EXTI_TypeDef { volatile uint32_t INTENR, RTENR, FTENR; SimW1c INTFR; };
extern BKP_TypeDef r_bk;
#define BKP (&r_bk)
extern GPIO_TypeDef r_ga, r_gb; extern DMA_TypeDef r_dma; extern DMA_Channel_TypeDef r_ch[9];
extern TIM_TypeDef r_t1; extern USART_TypeDef r_u1; extern AFIO_TypeDef r_af; extern EXTI_TypeDef r_ex;
#define GPIOA (&r_ga)
#define GPIOB (&r_gb)
#define DMA1 (&r_dma)
#define DMA1_Channel1 (&r_ch[1])
#define DMA1_Channel2 (&r_ch[2])
#define DMA1_Channel3 (&r_ch[3])
#define DMA1_Channel4 (&r_ch[4])
#define DMA1_Channel5 (&r_ch[5])
#define DMA1_Channel6 (&r_ch[6])
#define DMA1_Channel7 (&r_ch[7])
#define DMA1_Channel8 (&r_ch[8])
#define TIM1 (&r_t1)
#define USART1 (&r_u1)
#define AFIO (&r_af)
#define EXTI (&r_ex)
enum { EXTI0_IRQn, EXTI15_10_IRQn, DMA1_Channel2_IRQn, DMA1_Channel3_IRQn, DMA1_Channel4_IRQn, DMA1_Channel5_IRQn, USART1_IRQn };
enum { ENABLE = 1, RCC_AHBPeriph_DMA1 = 0, RCC_APB2Periph_TIM1 = 0, RCC_APB2Periph_USART1 = 0 };
inline void NVIC_EnableIRQ(int) {}
inline void RCC_AHBPeriphClockCmd(int, int) {}
inline void RCC_APB2PeriphClockCmd(int, int) {}
#define TIM_CEN                                 ((uint16_t)0x0001) /* Counter enable */
#define TIM_CC1DE                               ((uint16_t)0x0200) /* Capture/Compare 1 DMA request enable */
#define TIM_CC2DE                               ((uint16_t)0x0400) /* Capture/Compare 2 DMA request enable */
#define TIM_CC3DE                               ((uint16_t)0x0800) /* Capture/Compare 3 DMA request enable */
#define TIM_CC4DE                               ((uint16_t)0x1000) /* Capture/Compare 4 DMA request enable */
#define TIM_UG                                  ((uint8_t)0x01) /* Update Generation */
#define TIM_CC1E                                ((uint16_t)0x0001) /* Capture/Compare 1 output enable */
#define TIM_CC3NE                               ((uint16_t)0x0400) /* Capture/Compare 3 Complementary output enable */
#define TIM_CC4E                                ((uint16_t)0x1000) /* Capture/Compare 4 output enable */
#define TIM_MOE                                 ((uint16_t)0x8000) /* Main Output enable */
#define USART_STATR_IDLE                        ((uint16_t)0x0010) /* IDLE line detected */
#define USART_STATR_TC                          ((uint16_t)0x0040) /* Transmission Complete */
#define USART_CTLR1_RE                          ((uint16_t)0x0004) /* Receiver Enable */
#define USART_CTLR1_TE                          ((uint16_t)0x0008) /* Transmitter Enable */
#define USART_CTLR1_IDLEIE                      ((uint16_t)0x0010) /* IDLE Interrupt Enable */
#define USART_CTLR1_UE                          ((uint16_t)0x2000) /* USART Enable */
#define USART_CTLR3_DMAR                        ((uint16_t)0x0040) /* DMA Enable Receiver */
#define USART_CTLR3_DMAT                        ((uint16_t)0x0080) /* DMA Enable Transmitter */
