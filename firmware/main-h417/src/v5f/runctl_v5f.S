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
 * and passes any other ecall to HardFault_Handler (logged, reset), but the one of pa_cache_set() below.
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

 * The same call blocks the external memory range for this core (PMP, RM 4.3), 0x60000000 to 0xDFFFFFFF, for reads, writes
 * and fetches, locked, so interrupts are covered too. Only V3F uses that range (the display bus). Without it this core
 * reaches there on its own while it runs code that holds values like 0x80000000 in registers (CreepLogic) [V]: that is the
 * unused NAND bank of the display's bus controller, at its reset timing (0xFCFCFCFC). Each hit stops the bus for 15.8 us and
 * takes 2 bytes out of the display's transfer: 1 pixel lost per model step, the picture leans. Counted at the WRX pin
 * 2026-12-22 (docs/bringup/FP-run-log.md FP.44): 28 to 48 of 30720 pulses lost without the block, the same count and stall
 * from one deliberate read of 0x80000000. A read of 0xC0000000 (unused SDRAM bank) freezes the whole chip [V].
 * How the core comes to it (speculative load or fetch) is not known [I]. The block stops it [V].
 * Not cured by this: an interrupt during a hardware divide still stops the core. Keep -mno-div (system/SoftDiv.h).
 */
#if defined(Core_V5F)
    .equ PA_V5F_RUN_CTLR, 0x123733E0
    .equ PA_V5F_PMP_LO,  0x18000000      /* 0x60000000 >> 2 */
    .equ PA_V5F_PMP_HI,  0x38000000      /* 0xE0000000 >> 2 */
    .equ PA_V5F_PMP_CFG, 0x008F888F      /* TOR, locked: channel 0 (up to LO) open, 1 (LO to HI) closed, 2 (from HI) open */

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
    li t1, 0x100                 /* R32_DBGMCU_CR (RM 45.2.1), IWDG_STOP: the watchdog waits while the debugger halts this core */
    csrs 0x7C0, t1
    csrr t1, 0x7C0
    sw t1, pa_dbg_readback, t0
    li t1, PA_V5F_PMP_LO
    csrw 0x3B0, t1
    li t1, PA_V5F_PMP_HI
    csrw 0x3B1, t1
    li t1, -1
    csrw 0x3B2, t1
    li t1, PA_V5F_PMP_CFG
    csrw 0x3A0, t1
    csrr t1, 0x3A0
    sw t1, pa_pmp_readback, t0
    csrr t0, mepc
    addi t0, t0, 4               /* return past the ecall */
    csrw mepc, t0
    mret
1:
    la t1, pa_cache_ecall
    bne t0, t1, 3f               /* any other ecall is a fault */
    /* The cache keeps its lines over a reset and a new flash. With lines left in it the core runs code of the image before
     * [I, fits both bad starts of 12-24: only 16 KB of indexes were cleared then]. So all are cleared: by index over both ways and
     * more, off and on, then by address over the whole code flash. This code is in ITCM, which is not cached. */
    csrr t1, 0xBC2               /* CACHE_STRTG_CTLR, RM 4.2.3.9 */
    ori t1, t1, 2                /* off */
    csrw 0xBC2, t1
    fence
    li a2, 2                     /* two rounds */
7:
    li t0, 0                     /* OPCACHE_CTLR, RM 4.2.3.15: invalidate, by index */
    li a1, 0x10000
5:
    csrw 0xBD0, t0
    addi t0, t0, 32
    bltu t0, a1, 5b
    beqz a0, 6f                  /* only off */
    li t0, 0x0E000002            /* the ranges over the flash and ic_disable off, the flash range on */
    not t0, t0
    and t1, t1, t0
    li t0, 0x01000000
    or t1, t1, t0
    csrw 0xBC2, t1
    fence
    addi a2, a2, -1
    bnez a2, 7b
    li t0, 4                     /* the same by address */
    li a1, 0x000F0000            /* 960 KB */
8:
    csrw 0xBD0, t0
    addi t0, t0, 32
    bltu t0, a1, 8b
6:
    fence
    .word 0x0000100F             /* fence.i */
    csrr t1, 0xBC2
    sw t1, pa_cache_readback, t0
    csrr t0, mepc
    addi t0, t0, 4
    csrw mepc, t0
    mret
3:
    j HardFault_Handler

/* void pa_cache_set(uint32_t on): bench trial, console 'flash cache' (board/FlashTry) */
    .section .text.pa_cache_set,"ax",@progbits
    .align 2
    .global pa_cache_set
pa_cache_set:
    .option push
    .option norvc
pa_cache_ecall:
    ecall
    .option pop
    ret

    .section .sbss.pa_cache_readback,"aw",@nobits
    .align 2
    .global pa_cache_readback
pa_cache_readback:
    .zero 4

    .section .sbss.pa_dbg_readback,"aw",@nobits
    .align 2
    .global pa_dbg_readback
pa_dbg_readback:
    .zero 4

    .section .sbss.pa_pmp_readback,"aw",@nobits
    .align 2
    .global pa_pmp_readback
pa_pmp_readback:
    .zero 4

    .section .sbss.pa_runctl_readback,"aw",@nobits
    .align 2
    .global pa_runctl_readback
pa_runctl_readback:
    .zero 4
#endif
