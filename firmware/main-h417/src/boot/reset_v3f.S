/*
 * reset_v3f.S - reset entry of the V3F image, replacing the SDK's weak handle_reset.
 *
 * After any reset that is not power-on (debugger reset, software reset) the V5F core is released at
 * PFIC_WAKEIP1.IP_RELOAD1, which resets to 0: the V5F then runs this V3F image, copies code over the
 * V3F's, clears its .bss and prints on the same UART (RM V1.7 4.7.5.52). Seen on the board 2026-12-13:
 * doubled console text, V5F ra/sp inside V3F code and stack, V3F tick frozen.
 *
 * Fix: only hart 0 (V3F) runs the image. Any other hart touches no RAM. It polls WAKEIP1 until the V3F
 * gives it a start address (NVIC_WakeUp_V5F in Cores::begin), then jumps there.
 * The rest is the SDK sequence (startup_ch32h417_v3f.S, SDK 2.30000), and one debug bit.
 */
    .equ PFIC_WAKEIP1, 0xE000E724

    .section .handle_reset,"ax",@progbits
    .align 1
    .global handle_reset
handle_reset:
    csrr t0, mhartid
    bnez t0, park_other_hart

.option push
.option norelax
    la gp, __global_pointer$
.option pop
    la sp, _eusrstack

/* Load loadcode section from flash to RAM */
    la a0, _loadcode_lma
    la a1, _loadcode_vma_start
    la a2, _loadcode_vma_end
    bgeu a1, a2, 2f
1:
    lw t0, (a0)
    sw t0, (a1)
    addi a0, a0, 4
    addi a1, a1, 4
    bltu a1, a2, 1b
2:
    call _loadcode_vma_start     /* SDK _load_base: the only code in .load (PLL 70 MHz, copy highcode, .data, .bss) */

/* Prefetch, nesting level, nesting and hardware stack */
    li t0, 0x123703E1
    csrw 0xBC0, t0
    li t0, 0x01
    csrw 0xBC1, t0
    li t0, 0x07
    csrw 0x804, t0
/* R32_DBGMCU_CR (RM 45.2.1), IWDG_STOP: V5F's watchdog waits while the debugger halts this core */
    li t0, 0x100
    csrs 0x7C0, t0
/* Floating point, global interrupt, privilege mode */
    li t0, 0x6088
    csrw mstatus, t0
/* Vector table mode and base */
    la t0, _highcode_vma_start   /* SDK _vector_base: .vector opens .highcode */
    ori t0, t0, 3
    csrw mtvec, t0

    la t0, main
    csrw mepc, t0
    mret

/* Not the V3F: interrupts off, wait for a start address, jump. Registers only. */
park_other_hart:
    csrci mstatus, 8
    li t1, PFIC_WAKEIP1
1:
    lw t0, 0(t1)
    andi t0, t0, -2              /* drop SHUTDOWN1, keep IP_RELOAD1 */
    beqz t0, 1b
    jr t0
