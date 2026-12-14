/*
 * Tick_v3f.cpp - millis() and micros() for the V3F image, on TIM7.
 *
 * Not a SysTick: STK_ISR (RM 4.6) holds the flags of both system timers in one register, and clearing a flag is a
 * read-modify-write. V5F owns SysTick0 (system/Arduino_h417.cpp), so V3F never writes STK_ISR.
 * TIM7 counts HCLK (RM 3.3.1 Figure 3-2, basic timers on HCLK): prescaler to 1 MHz, update every 1 ms. Its interrupt
 * also paces the V3F loop: the loop sleeps in WFI and wakes on it (v3f/main.cpp).
 */
#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/Tick_v3f.h"

#include "system/Arduino_h417.h"

#include "board_config.h"

namespace {

volatile uint32_t s_ms;
volatile uint32_t s_ms_polled;

constexpr uint32_t kCountHz = 1000000u;
static_assert(CFG_HCLK_HZ % kCountHz == 0u && CFG_HCLK_HZ / kCountHz <= 65536u, "TIM7 prescaler to 1 MHz");
static_assert(kCountHz % CFG_V3F_TICK_HZ == 0u, "whole counts per tick");
constexpr uint32_t kPerTick = kCountHz / CFG_V3F_TICK_HZ;

}  // namespace

extern "C" void TIM7_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void TIM7_IRQHandler(void)
{
    if (TIM7->INTFR & TIM_IT_Update) {
        TIM7->INTFR = (uint16_t)~TIM_IT_Update;   /* write 0 to clear, others written 1: no read-modify-write */
        s_ms++;
    }
}

namespace Tick {

void begin()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM7, ENABLE);   /* before the wake: RCC is shared */
    TIM7->CTLR1  = 0u;
    TIM7->PSC    = (uint16_t)(CFG_HCLK_HZ / kCountHz - 1u);
    TIM7->ATRLR  = (uint16_t)(kPerTick - 1u);
    TIM7->SWEVGR = TIM_PSCReloadMode_Immediate;          /* UG: load PSC now */
    TIM7->INTFR  = 0u;
    TIM7->DMAINTENR = TIM_IT_Update;
    TIM7->CTLR1  = TIM_CEN;
    NVIC_EnableIRQ(TIM7_IRQn);                           /* gives the line to V3F (RM 4.7, PFIC_IALLOCR) */
}

}  // namespace Tick

/* A tick the interrupt has not taken yet (interrupts off) is counted here, so deadlines never depend on it. */
uint32_t millis()
{
    if (TIM7->INTFR & TIM_IT_Update) {
        uint32_t gie;
        __asm volatile("csrr %0, 0x800" : "=r"(gie));
        __disable_irq();
        if (TIM7->INTFR & TIM_IT_Update) {
            TIM7->INTFR = (uint16_t)~TIM_IT_Update;
            s_ms++;
            s_ms_polled++;
        }
        __asm volatile("csrw 0x800, %0" : : "r"(gie));
    }
    return s_ms;
}

uint32_t tickPolled() { return s_ms_polled; }

uint32_t micros()
{
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    uint32_t ms  = s_ms;
    uint32_t cnt = TIM7->CNT;
    if (TIM7->INTFR & TIM_IT_Update) {
        ms++;
        cnt = TIM7->CNT;
    }
    __asm volatile("csrw 0x800, %0" : : "r"(gie));
    return ms * 1000u + cnt;
}

#endif  /* CH32H417 && Core_V3F */
