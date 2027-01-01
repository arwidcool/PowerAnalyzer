/* PC stand-in for system/Arduino_h417.h (test/panelloss_test.cpp) */
#pragma once
#include <stddef.h>
#include <stdint.h>
struct USART_TypeDef { uint16_t STATR, DATAR, BRR, CTLR1, CTLR2, CTLR3; };
extern USART_TypeDef g_usart2;
#define USART2 (&g_usart2)
enum { PA2 = 2, PA3 = 3 };
enum { GPIO_Mode_AF_PP, GPIO_Mode_IN_FLOATING, GPIO_Speed_High, ENABLE, USART2_IRQn, RCC_HB1Periph_USART2 };
enum { USART_CTLR1_M = 1, USART_CTLR1_PCE = 2, USART_CTLR1_PS = 4, USART_CTLR1_TE = 8, USART_CTLR1_RE = 16, USART_CTLR1_IDLEIE = 32, USART_CTLR1_UE = 64,
       USART_CTLR2_STOP = 1, USART_CTLR3_RTSE = 1, USART_CTLR3_CTSE = 2, USART_CTLR3_DMAT = 4, USART_CTLR3_DMAR = 8,
       USART_STATR_PE = 1, USART_STATR_FE = 2, USART_STATR_NE = 4, USART_STATR_ORE = 8 };
inline void RCC_HB1PeriphClockCmd(uint32_t, int) {}
inline void NVIC_EnableIRQ(int) {}
inline void pinAlternate(uint8_t, uint8_t, int, int) {}
uint32_t millis();
uint32_t micros();
