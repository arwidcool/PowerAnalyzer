/*
 * Arduino_h417.cpp - main() and the 1 ms tick of the V5F image, the main core. See Arduino_h417.h.
 * GPIO calls: shared/Gpio_h417.cpp. The V3F image has its own main() and tick (v3f/main.cpp, v3f/Tick_v3f.cpp).
 *
 * Guarded on CH32H417 + Core_V5F so the V3F image never builds it.
 */
#if defined(CH32H417) && defined(Core_V5F)

#include "pa_irq.h"
#include "system/Arduino_h417.h"

#include "board_config.h"
#include "fixmath.h"

namespace {

volatile uint32_t s_ms;
volatile uint32_t s_ms_polled;            /* ticks counted by millis() because the interrupt was not taken */

/* STK_CTLR_0 (RM 4.6.1.1): EN, IE, HCLK source, auto reload. Counts up to CMP, then 0.
 * The system timer counts HCLK whichever core runs it (RM 3.3.1 Figure 3-2: "to Core System timer" after FPRE),
 * not the V5F core clock: so CFG_HCLK_HZ, never SystemCoreClock (400 MHz here). Only V5F uses a SysTick: the shared
 * STK_ISR flags are never cleared by two cores (V3F ticks on TIM7). */
constexpr uint32_t kStkCtlr    = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3);
constexpr uint32_t kTickPerUs  = CFG_HCLK_HZ / 1000000u;
static_assert(CFG_HCLK_HZ % (1000000u * CFG_TICK_HZ / 1000u) == 0u, "whole counts per tick");

void tickInit()
{
    SysTick0->CTLR  = 0u;
    SysTick0->ISR  &= ~1u;
    SysTick0->CNT   = 0u;
    SysTick0->CMP   = CFG_HCLK_HZ / CFG_TICK_HZ - 1u;
    SysTick0->CTLR  = kStkCtlr;
    NVIC_EnableIRQ(SysTick0_IRQn);
}

/* Cold code runs from flash (ldscripts .flashcode, MEMORY_MAP rule 2) through the 32 KB instruction cache: 223 us became 1 us
 * [V] 12-24. Its registers CACHE_STRTG_CTLR (0xBC2) and OPCACHE_CTLR (0xBD0) are machine-only and main() runs in user mode:
 * written here they trap and the chip resets in a loop (bench 12-15). pa_cache_set (v5f/runctl_v5f.S) writes them by an ecall. */

}  // namespace

extern "C" void paTick(uint32_t pc);   /* board/Watchdog.cpp */
extern "C" void paPlanTick();          /* board/Acq.cpp */

extern "C" void SysTick0_Handler(void) PA_IRQ;
extern "C" void SysTick0_Handler(void)
{
    if (SysTick0->ISR & 1u) {   /* millis() may have counted this tick already */
        SysTick0->ISR &= ~1u;
        s_ms++;
        uint32_t pc;
        __asm volatile("csrr %0, mepc" : "=r"(pc));
        paTick(pc);
        paPlanTick();
    }
}

extern "C" void __libc_init_array(void);

/* V3F woke this core with the clock tree, VIO18 and its own pins already set (v3f/main.cpp). The V5F SDK has no
 * SystemInit(): the clocks are V3F's. */
int main(void)
{
    __asm volatile(".global pa_runctl_ecall\npa_runctl_ecall: ecall" : : : "t0", "t1", "memory");   /* v5f/runctl_v5f.S: branch prediction off, before the first interrupt */
    PA_IRQ_SETUP();   /* before the first interrupt */
    /* C++ global constructors (DebugSerial and the rest). WCH's startup is C-only and never calls this:
     * without it every global object is zero, so the console wrote to a null USART. */
    __libc_init_array();

    SystemAndCoreClockUpdate();
    tickInit();
    setup();
    for (;;) {
        loop();
    }
}

/* Counts a tick the interrupt has not taken yet, so deadlines and the console never depend on the interrupt.
 * Interrupts off around the check so the handler cannot count the same tick. */
uint32_t millis()
{
    if (SysTick0->ISR & 1u) {
        uint32_t gie;
        __asm volatile("csrr %0, 0x800" : "=r"(gie));
        __disable_irq();
        if (SysTick0->ISR & 1u) {
            SysTick0->ISR &= ~1u;
            s_ms++;
            s_ms_polled++;
        }
        __asm volatile("csrw 0x800, %0" : : "r"(gie));
    }
    return s_ms;
}

uint32_t tickPolled() { return s_ms_polled; }

/* One consistent read, no retry loop: interrupts off, and a tick that wrapped the counter but is not
 * counted yet is added here (the counter is then re-read past the wrap). */
uint32_t micros()
{
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    uint32_t ms  = s_ms;
    uint32_t cnt = SysTick0->CNT;
    if (SysTick0->ISR & 1u) {
        ms++;
        cnt = SysTick0->CNT;
    }
    __asm volatile("csrw 0x800, %0" : : "r"(gie));
    return ms * 1000u + Fix::div<kTickPerUs>(cnt);
}

#endif  /* CH32H417 && Core_V5F */
