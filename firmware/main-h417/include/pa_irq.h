/* pa_irq.h - the one way to mark an interrupt handler.
 *
 * V5F: the handler saves its registers itself (plain "interrupt"), and main() turns the core's hardware stack off.
 * Not a crash fix: the core crashed the same with it off (HW26-run-log). Branch prediction off is the fix
 * (v5f/runctl_v5f.S). It stays because every crash-free run was made this way; the hardware stack with branch
 * prediction off is not tested.
 * V3F: the hardware stack stays on.
 */
#pragma once
#include <stdint.h>
#if defined(Core_V5F)
#define PA_IRQ __attribute__((interrupt))
/* Which handler runs, for the restart that finds the core inside one (board/Watchdog, 'wdt'). Handlers do not nest here. */
extern "C" uint32_t pa_irq_in, pa_irq_n, pa_irq_pc;   /* n, pc: of the USB-C receiver only (board/UsbPd.cpp) */
struct PaCrumb {
    explicit inline __attribute__((always_inline)) PaCrumb(uint32_t id) { *(volatile uint32_t *)&pa_irq_in = id; }
    inline __attribute__((always_inline)) ~PaCrumb() { *(volatile uint32_t *)&pa_irq_in = 0u; }
};
#define PA_IRQ_SETUP() __asm volatile("li t0, 0\n csrw 0x804, t0" : : : "t0")   /* HW_POPDM_CTLR: hardware stack and nesting off */
#else
#define PA_IRQ __attribute__((interrupt("WCH-Interrupt-fast")))
#define PA_IRQ_SETUP() ((void)0)
struct PaCrumb { explicit PaCrumb(unsigned) {} ~PaCrumb() {} };
#endif
