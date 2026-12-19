/* pa_irq.h - the one way to declare an interrupt handler.
 *
 * The V203 startup (startup_ch32v20x_D6.S) turns the hardware stack and nesting on (CSR 0x804 = 3), which is what
 * WCH-Interrupt-fast expects: the core saves the registers, the handler returns with mret only.
 */
#pragma once
#define PA_IRQ __attribute__((interrupt("WCH-Interrupt-fast")))
