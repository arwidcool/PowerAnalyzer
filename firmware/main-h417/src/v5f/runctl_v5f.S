/*
 * runctl_v5f.S - sets the V5F run control register CPU_RUN_CTLR (CSR 0xBC0) to documented bits only.
 *
 * The SDK startup (startup_ch32h417_v5f.S, SDK 2.30000) writes 0x1237B3E0: next-branch prediction on (bit 15)
 * and two reserved bits set (13, 12). With that value a6 in SoftRange::step held a random value in the middle of the
 * code that had just used it, then a misaligned store trap reset the chip [V]. Why the core does it is not known.
 * Bench 2026-12-16, two code layouts, same image each time, only this value changed: bit 15 set resets within
 * seconds in nearly every run, bit 15 clear never did. Counts: docs/bringup/HW26-run-log.md.
 *
 * 0xBC0 is machine-only and main() runs in user mode, so main() makes one ecall before the first interrupt
 * (label pa_runctl_ecall in system/Arduino_h417.cpp). This handler replaces the SDK's weak Ecall_U_Mode_Handler
 * and passes any other ecall to HardFault_Handler (logged, reset).
 *
 * Value 0x123733E0 (RM V1.7 4.2.3.7): the SDK value with bit 15 cleared, nothing else changed.
 *   31:16 0x1237  floating-point clock dividers: SDK and reset value (no floating-point instruction in this image)
 *   15    0       nlp_en: next-branch prediction OFF. The bit that decides it.
 *   14    0       ghr_en: global history off, as the SDK and reset value
 *   13:12 3       reserved: written as the SDK does, read back 0. Bench: clearing them changes nothing
 *   11    0       reserved
 *   10    0       lsu_dual: off, as the SDK and reset value
 *   9:8   3       reserved: reset value and SDK
 *   7     1       nmi_ie: NMI on nesting overflow, as the SDK
 *   6     1       int_fence: as the SDK
 *   5     1       non_usta: CSR 0x800 reaches MIE and MPIE from user mode, as the SDK (interrupt on/off needs it)
 *   4:0   0       reserved
 * The value read back is kept in pa_runctl_readback ('ver' prints it): 0x123703E0 on the board.
 * Not cured by this: an interrupt during a hardware divide still stops the core. Keep -mno-div (system/SoftDiv.h).
 */
#if defined(Core_V5F)
    .equ PA_V5F_RUN_CTLR, 0x123733E0

    .section .text.Ecall_U_Mode_Handler,"ax",@progbits
    .align 1
    .global Ecall_U_Mode_Handler
Ecall_U_Mode_Handler:
    csrr t0, mepc
    la t1, pa_runctl_ecall
    bne t0, t1, 1f               /* any other ecall is a fault */
    li t1, PA_V5F_RUN_CTLR
    csrw 0xBC0, t1
    csrr t1, 0xBC0
    sw t1, pa_runctl_readback, t0
    csrr t0, mepc
    addi t0, t0, 4               /* return past the ecall */
    csrw mepc, t0
    mret
1:
    j HardFault_Handler

    .section .sbss.pa_runctl_readback,"aw",@nobits
    .align 2
    .global pa_runctl_readback
pa_runctl_readback:
    .zero 4
#endif
