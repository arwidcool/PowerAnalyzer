/*
 * Hal_h417.cpp - Hal backend for the WCH noneos SDK on the CH32H417 V5F core (the main core, owner 2026-12-14).
 *
 * Same shape as the Water Meter's Hal_wch.cpp. The one system/ file that differs per board.
 */
#if defined(CH32H417) && defined(Core_V5F)

#include "pa_irq.h"
#include "board_pins.h"
#include "boot_map.h"
#include "system/Arduino_h417.h"
#include "system/DbgUart_h417.h"
#include "system/Hal.h"

/* The debug console: USART7 on [H1] pins 5 (TX, PB6) and 7 (RX, PB5), DMA both ways (system/DbgUart_h417). */

namespace Hal {

uint32_t millis() { return ::millis(); }
uint32_t micros() { return ::micros(); }
void dbgBegin(uint32_t baud, uint32_t settle_ms) { DbgUart::begin(baud, settle_ms); }
void dbgEnd()                { DbgUart::end(); }
static void (*s_tee[2])(const char *, size_t);
void dbgTee(uint8_t slot, void (*fn)(const char *, size_t)) { s_tee[slot & 1u] = fn; }
void dbgWrite(const char *s, size_t n)
{
    DbgUart::write(s, n);
    for (auto fn : s_tee) {
        if (fn) {
            fn(s, n);
        }
    }
}
void dbgPoll()               { DbgUart::poll(); }
bool dbgTxIdle()             { return DbgUart::txIdle(); }
int  dbgAvailable()          { return DbgUart::available(); }
int  dbgRead()               { return DbgUart::read(); }

Reset resetCause()
{
    static Reset s_cause = Reset::Unknown;
    static bool  s_done  = false;

    if (!s_done) {
        s_done = true;
        const uint32_t f = RCC->RSTSCKR;

        /* Most specific first, as on the Water Meter boards. LOCKUPRSTF: a core lock-up. */
        if      (f & RCC_LOCKUPRSTF) s_cause = Reset::LowPower;
        else if (f & RCC_WWDGRSTF)   s_cause = Reset::Watchdog;
        else if (f & RCC_IWDGRSTF)   s_cause = Reset::Watchdog;
        /* Before SFTRSTF: the update loader resets once more after a power-up with the USB-B cable in. */
        else if (f & RCC_PORRSTF)    s_cause = Reset::PowerOn;
        else if (f & RCC_SFTRSTF)    s_cause = Reset::Software;
        else if (f & RCC_PINRSTF)    s_cause = Reset::Pin;
        else                         s_cause = Reset::Unknown;

        RCC->RSTSCKR |= RCC_RMVF;
    }
    return s_cause;
}

const char *resetName(Reset r)
{
    switch (r) {
        case Reset::PowerOn:  return "POWER-ON";
        case Reset::Pin:      return "PIN";
        case Reset::Software: return "SOFTWARE";
        case Reset::Watchdog: return "WATCHDOG";
        case Reset::LowPower: return "LOCK-UP";
        case Reset::BrownOut: return "BROWN-OUT";
        default:              return "UNKNOWN";
    }
}

/* ESIG unique ID, 96 bits at 0x1FFFF7E8/EC/F0: CH32H417 RM V1.7 chapter 39. */
void uid(uint32_t out[3])
{
    const volatile uint32_t *esig = reinterpret_cast<const volatile uint32_t *>(0x1FFFF7E8u);
    out[0] = esig[0];
    out[1] = esig[1];
    out[2] = esig[2];
}

/* CSR 0x800 (GINTENR) is the global-enable view the SDK's __disable_irq() clears; save and restore it whole. */
uint32_t irqDisable()
{
    uint32_t saved;
    __asm volatile("csrr %0, 0x800" : "=r"(saved));
    __disable_irq();
    return saved;
}

void irqRestore(uint32_t saved) { __asm volatile("csrw 0x800, %0" : : "r"(saved)); }

void reboot() { NVIC_SystemReset(); }

void rebootToLoader()   /* src/loader reads the pair after the reset: include/boot_map.h */
{
    volatile uint32_t *const req = (volatile uint32_t *)BOOT_REQ_ADDR;
    req[0] = BOOT_REQ_UPDATE;
    req[1] = ~BOOT_REQ_UPDATE;
    __asm volatile("fence");
    NVIC_SystemReset();
}

__attribute__((weak)) void onFault(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}

}  // namespace Hal

/*
 * HardFault_Handler - the startup's weak vector, made strong. MEPC is the faulting PC, MCAUSE the cause,
 * MTVAL the bad address. Passed into Hal::onFault(), then reset. Nothing here may assume the stack or console.
 */
extern "C" void HardFault_Handler(void) PA_IRQ;
extern "C" void HardFault_Handler(void)
{
    uint32_t pc, cause, tval, ra;
    __asm volatile("csrr %0, mepc" : "=r"(pc));
    __asm volatile("csrr %0, mcause" : "=r"(cause));
    __asm volatile("csrr %0, mtval" : "=r"(tval));
    __asm volatile("mv %0, ra" : "=r"(ra));
    Hal::onFault(pc, ra, cause, tval, 0u);
    Hal::reboot();
    for (;;) {}   /* fw-rules: allow(spin) unreachable: the reset request above never returns */
}

/* The other traps: logged and rebooted the same way. WCH's startup leaves them in an endless loop, output still on. */
extern "C" void NMI_Handler(void) __attribute__((alias("HardFault_Handler")));
extern "C" void Ecall_M_Mode_Handler(void) __attribute__((alias("HardFault_Handler")));
/* Ecall_U_Mode_Handler: v5f/runctl_v5f.S. It serves the one ecall in main() and sends every other one to HardFault_Handler. */
extern "C" void Break_Point_Handler(void) __attribute__((alias("HardFault_Handler")));

#endif  /* CH32H417 && Core_V5F */
