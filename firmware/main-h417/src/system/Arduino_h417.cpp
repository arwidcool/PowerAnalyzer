/*
 * Arduino_h417.cpp - main() and the 1 ms tick of the V5F image, the main core. See Arduino_h417.h.
 * GPIO calls: shared/Gpio_h417.cpp. The V3F image has its own main() and tick (v3f/main.cpp, v3f/Tick_v3f.cpp).
 *
 * Guarded on CH32H417 + Core_V5F so the V3F image never builds it.
 */
#if defined(CH32H417) && defined(Core_V5F)

#include "system/Arduino_h417.h"

#include "board_config.h"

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

/* ==== opt5: V5F instruction cache for the code that runs from flash (ldscripts .flashcode, MEMORY_MAP rule 2) ====
 * RM 4.2.3.9 CACHE_STRTG_CTLR, CSR 0xBC2, reset 0x0F000003: caching allowed in all four ranges, ic_disable (bit 1)
 * = 1, so the cache is off; WCH's startup never writes it. We allow only ic_code_strtg (bit 24, 0x00000000-0x1FFFFFFF:
 * the flash) and clear ic_disable. ITCM, DTCM and the shared SRAM (0x2xxxxxxx) stay uncached, so nothing that DMA or
 * the V3F writes can go stale. The flash is never written while the image runs (no erase or program in the V5F or V3F
 * images; settings and calibration are in the I2C EEPROM). No D-cache (RM 4.2.3.9), PMP unused (CACHE_PMP_OVR 0).
 * Before turning it on, every line is invalidated by index through OPCACHE_CTLR (CSR 0xBD0, RM 4.2.3.15, opcode
 * 00 = invalidate, Idx_mode 0): 32 KB, 2 ways (MEMINFO, RM 4.2.3.16), so 16 KB of index range, one write per
 * 32-byte step (the register holds the address from bit 5). fence.i after, so no fetch is from before the switch. */
constexpr uint32_t kIcCodeOnly = 1u << 24;   /* ic_code_strtg = 1, ic_disable = 0, other ranges 0 */
constexpr uint32_t kIcIndexSpan = 16u * 1024u;
constexpr uint32_t kIcStep      = 32u;

void icacheOn()
{
    for (uint32_t a = 0u; a < kIcIndexSpan; a += kIcStep) {
        __asm volatile("csrw 0xBD0, %0" : : "r"(a));   /* opcode 00, Idx_mode 0: invalidate this index */
    }
    __asm volatile("csrw 0xBC2, %0" : : "r"(kIcCodeOnly));
    __asm volatile("fence.i" ::: "memory");
}
/* ==== end opt5 ==== */

}  // namespace

extern "C" void SysTick0_Handler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void SysTick0_Handler(void)
{
    if (SysTick0->ISR & 1u) {   /* millis() may have counted this tick already */
        SysTick0->ISR &= ~1u;
        s_ms++;
    }
}

extern "C" void __libc_init_array(void);

/* V3F woke this core with the clock tree, VIO18 and its own pins already set (v3f/main.cpp). The V5F SDK has no
 * SystemInit(): the clocks are V3F's. */
int main(void)
{
    icacheOn();   /* first: cold code (init, console) runs from flash */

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
    return ms * 1000u + cnt / kTickPerUs;
}

#endif  /* CH32H417 && Core_V5F */
