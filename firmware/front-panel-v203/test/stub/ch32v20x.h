/* ch32v20x.h (stub) - the registers src/loader/Loader.cpp uses, in RAM, for test/loader_test.cpp. Bit values copied
 * from the SDK header. */
#pragma once
#include <stdint.h>

#define R32(n) volatile uint32_t n
struct GPIO_TypeDef { R32(CFGLR); R32(CFGHR); R32(INDR); R32(OUTDR); R32(BSHR); R32(BCR); };
struct FLASH_TypeDef { R32(KEYR); R32(STATR); R32(CTLR); R32(ADDR); R32(MODEKEYR); };
struct CRC_TypeDef { R32(DATAR); R32(CTLR); };
struct RCC_TypeDef { R32(CTLR); R32(CFGR0); R32(AHBPCENR); R32(APB1PCENR); R32(APB2PCENR); R32(RSTSCKR); };
struct AFIO_TypeDef { R32(PCFR2); };
struct PWR_TypeDef { R32(CTLR); };
struct BKP_TypeDef { R32(DATAR1); R32(DATAR3); };
struct TIM_TypeDef { R32(CTLR1); R32(PSC); R32(ATRLR); R32(CH1CVR); R32(CHCTLR1); R32(CCER); R32(SWEVGR); };
struct IWDG_TypeDef { R32(CTLR); };
struct SysTick_TypeDef { R32(CTLR); };
struct DMA_TypeDef { R32(INTFR); R32(INTFCR); };
struct DMA_Channel_TypeDef { R32(CFGR); R32(CNTR); R32(PADDR); R32(MADDR); };
struct USART_TypeDef { volatile uint16_t STATR, DATAR, BRR, CTLR1, CTLR2, CTLR3; };

static GPIO_TypeDef  s_ga, s_gb;
static FLASH_TypeDef s_fr;
static CRC_TypeDef   s_cr;
static RCC_TypeDef   s_rr;
static AFIO_TypeDef  s_ar;
static PWR_TypeDef   s_pr;
static BKP_TypeDef   s_br;
static IWDG_TypeDef  s_iw;
static TIM_TypeDef   s_t4;
static SysTick_TypeDef s_sr;
static DMA_TypeDef   s_dr;
static DMA_Channel_TypeDef s_dc[9];
static USART_TypeDef s_u1, s_u4;
#define GPIOA (&s_ga)
#define GPIOB (&s_gb)
#define FLASH (&s_fr)
#define CRC (&s_cr)
#define RCC (&s_rr)
#define AFIO (&s_ar)
#define PWR (&s_pr)
#define BKP (&s_br)
#define IWDG (&s_iw)
#define SysTick (&s_sr)
#define TIM4 (&s_t4)
#define DMA1 (&s_dr)
#define DMA1_Channel1 (&s_dc[1])
#define DMA1_Channel2 (&s_dc[2])
#define DMA1_Channel4 (&s_dc[4])
#define DMA1_Channel5 (&s_dc[5])
#define DMA1_Channel8 (&s_dc[8])
#define USART1 (&s_u1)
#define UART4 (&s_u4)

#define PWR_CTLR_DBP                            ((uint16_t)0x0100)
#define RCC_RMVF                                ((uint32_t)0x01000000)
#define RCC_ADCPRE                              ((uint32_t)0x0000C000)
#define RCC_AFIOEN                              ((uint32_t)0x00000001)
#define RCC_BKPEN                               ((uint32_t)0x08000000)
#define RCC_CFGR0_MCO                           ((uint32_t)0x07000000)
#define RCC_CRCEN                               ((uint16_t)0x0040)
#define RCC_CSSON                               ((uint32_t)0x00080000)
#define RCC_DMA1EN                              ((uint16_t)0x0001)
#define RCC_FLITFEN                             ((uint16_t)0x0010)
#define RCC_HPRE                                ((uint32_t)0x000000F0)
#define RCC_HPRE_DIV1                           ((uint32_t)0x00000000)
#define RCC_HSEBYP                              ((uint32_t)0x00040000)
#define RCC_HSEON                               ((uint32_t)0x00010000)
#define RCC_HSERDY                              ((uint32_t)0x00020000)
#define RCC_HSION                               ((uint32_t)0x00000001)
#define RCC_IOPAEN                              ((uint32_t)0x00000004)
#define RCC_IOPBEN                              ((uint32_t)0x00000008)
#define RCC_IWDGRSTF                            ((uint32_t)0x20000000)
#define RCC_LPWRRSTF                            ((uint32_t)0x80000000)
#define RCC_PLLMULL                             ((uint32_t)0x003C0000)
#define RCC_PLLMULL4                            ((uint32_t)0x00080000)
#define RCC_PLLON                               ((uint32_t)0x01000000)
#define RCC_PLLRDY                              ((uint32_t)0x02000000)
#define RCC_PLLSRC                              ((uint32_t)0x00010000)
#define RCC_PLLSRC_HSE                          ((uint32_t)0x00010000)
#define RCC_PLLXTPRE                            ((uint32_t)0x00020000)
#define RCC_PORRSTF                             ((uint32_t)0x08000000)
#define RCC_PPRE1                               ((uint32_t)0x00000700)
#define RCC_PPRE1_DIV2                          ((uint32_t)0x00000400)
#define RCC_PPRE2                               ((uint32_t)0x00003800)
#define RCC_PPRE2_DIV1                          ((uint32_t)0x00000000)
#define RCC_PWREN                               ((uint32_t)0x10000000)
#define RCC_SFTRSTF                             ((uint32_t)0x10000000)
#define RCC_SRAMEN                              ((uint16_t)0x0004)
#define RCC_SW                                  ((uint32_t)0x00000003)
#define RCC_SWS                                 ((uint32_t)0x0000000C)
#define RCC_SW_PLL                              ((uint32_t)0x00000002)
#define RCC_USART1EN                            ((uint32_t)0x00004000)
#define RCC_USBPRE                              ((uint32_t)0x00400000)
#define RCC_WWDGRSTF                            ((uint32_t)0x40000000)
