/* pa_irq.h - the one way to mark an interrupt handler.
 *
 * V5F: the handler saves its registers itself (plain "interrupt"), and main() turns the core's hardware stack off.
 * Not a crash fix: the core crashed the same with it off (HW26-run-log). Branch prediction off is the fix
 * (v5f/runctl_v5f.S). It stays because every crash-free run was made this way; the hardware stack with branch
 * prediction off is not tested.
 * V3F: the hardware stack stays on.
 */
#pragma once
#if defined(Core_V5F)
#define PA_IRQ __attribute__((interrupt))
#define PA_IRQ_SETUP() __asm volatile("li t0, 0\n csrw 0x804, t0" : : : "t0")   /* HW_POPDM_CTLR: hardware stack and nesting off */
#else
#define PA_IRQ __attribute__((interrupt("WCH-Interrupt-fast")))
#define PA_IRQ_SETUP() ((void)0)
#endif
