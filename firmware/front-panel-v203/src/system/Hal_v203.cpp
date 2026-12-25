/*
 * Hal_v203.cpp - Hal backend for the WCH noneos SDK on the CH32V203 (front panel).
 *
 * Same shape as main-h417's Hal_h417.cpp. The one system/ file that differs per board.
 */
#include "reset_rule.h"
#include "boot_map.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/DbgUart_v203.h"
#include "system/Hal.h"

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

static uint8_t s_flags;
uint8_t resetFlags()
{
    (void)resetCause();
    return s_flags;
}

Reset resetCause()
{
    static Reset s_cause = Reset::Unknown;
    static bool  s_done  = false;

    if (!s_done) {
        s_done = true;
        const uint32_t f = RCC->RSTSCKR;
        s_flags          = (uint8_t)(f >> 24);

        static_assert(ResetRule::kLpwr == RCC_LPWRRSTF && ResetRule::kWwdg == RCC_WWDGRSTF && ResetRule::kIwdg == RCC_IWDGRSTF &&
                      ResetRule::kPor == RCC_PORRSTF && ResetRule::kSoft == RCC_SFTRSTF && ResetRule::kPin == RCC_PINRSTF,
                      "reset_rule.h bits");
        switch (ResetRule::cause(f)) {   /* power-on first: include/reset_rule.h */
            case ResetRule::PowerOn:  s_cause = Reset::PowerOn; break;
            case ResetRule::LowPower: s_cause = Reset::LowPower; break;
            case ResetRule::Watchdog: s_cause = Reset::Watchdog; break;
            case ResetRule::Software: s_cause = Reset::Software; break;
            case ResetRule::Pin:      s_cause = Reset::Pin; break;
            default:                  s_cause = Reset::Unknown; break;
        }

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
        case Reset::LowPower: return "LOW-POWER";
        case Reset::BrownOut: return "BROWN-OUT";
        default:              return "UNKNOWN";
    }
}

/* ESIG unique ID, 96 bits at 0x1FFFF7E8/EC/F0 (RM chapter 31, electronic signature). */
void uid(uint32_t out[3])
{
    const volatile uint32_t *esig = reinterpret_cast<const volatile uint32_t *>(0x1FFFF7E8u);
    out[0] = esig[0];
    out[1] = esig[1];
    out[2] = esig[2];
}

uint32_t irqDisable()
{
    uint32_t saved;
    __asm volatile("csrr %0, 0x800" : "=r"(saved));
    __disable_irq();
    return saved;
}

void irqRestore(uint32_t saved) { __asm volatile("csrw 0x800, %0" : : "r"(saved)); }

void reboot() { NVIC_SystemReset(); }

/* The update loader (src/loader) stays in update mode when it finds the request in BKP DATAR3. PWR_HOLD is already
 * saved in DATAR1 (board/Pins), so the loader keeps the instrument on. */
void rebootToLoader()
{
    RCC->APB1PCENR |= RCC_PWREN | RCC_BKPEN;
    PWR->CTLR |= PWR_CTLR_DBP;
    BKP->DATAR3 = (uint16_t)BOOT_REQ_MAGIC;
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

/* NMI_Handler is in board/Clock.cpp: the clock security system. */
