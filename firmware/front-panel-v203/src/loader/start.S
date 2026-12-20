/*
 * start.S - the panel update loader's reset entry at flash 0. Interrupts stay off (reset state) for the whole loader:
 * it polls. Copies the loader to RAM (code, constants, data: no flash read while a page is erased or programmed),
 * clears .bss, points mtvec at a reset (any trap restarts the chip) and runs loaderMain in RAM.
 * The firmware's own startup (at BOOT_APP_ADDR) sets sp, gp, mtvec and the interrupt CSRs again.
 */
    .section .start,"ax",@progbits
    .global loader_start
loader_start:
    la   sp, _stack_top
    la   a0, _ram_lma
    la   a1, _ram_start
    la   a2, _ram_end
1:  bgeu a1, a2, 2f
    lw   t0, 0(a0)
    sw   t0, 0(a1)
    addi a0, a0, 4
    addi a1, a1, 4
    j    1b
2:  la   a1, _bss_start
    la   a2, _bss_end
3:  bgeu a1, a2, 4f
    sw   zero, 0(a1)
    addi a1, a1, 4
    j    3b
4:  la   t0, loaderTrap
    csrw mtvec, t0
    la   t0, loaderMain
    jr   t0

    .balign 4
    .global loaderTrap
loaderTrap:
    li   t0, 0xE000E048     /* PFIC_CFGR: KEY3 + SYSRESET (core_riscv.h NVIC_SystemReset) */
    li   t1, 0xBEEF0080
    sw   t1, 0(t0)
5:  j    5b
