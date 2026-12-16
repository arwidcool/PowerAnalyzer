/*
 * start.S - reset entry at flash 0. Hart 0 (V3F) copies the loader to RAM and runs it there: no flash may be read
 * while it is erased or programmed. After any reset but power-on hart 1 (V5F) starts here too (RM 4.7.5.52): it
 * waits in its own ITCM, so it fetches no flash either, until V3F gives it a start address.
 */
    .equ PFIC_WAKEIP1, 0xE000E724
    .equ ITCM,         0x200A0000

    .section .start,"ax",@progbits
    .global loader_start
loader_start:
    csrr t0, mhartid
    bnez t0, other_hart

    la   sp, _stack_top
    la   a0, _ram_lma
    la   a1, _ram_start
    la   a2, _ram_end
1:  lw   t0, 0(a0)
    sw   t0, 0(a1)
    addi a0, a0, 4
    addi a1, a1, 4
    bltu a1, a2, 1b
    la   a2, _bss_end
2:  bgeu a1, a2, 3f
    sw   zero, 0(a1)
    addi a1, a1, 4
    j    2b
3:  la   t0, loaderTrap
    csrw mtvec, t0
    la   t0, loaderMain
    jr   t0

other_hart:
    csrci mstatus, 8
    la   a0, park
    la   a1, park_end
    li   a2, ITCM
1:  lw   t0, 0(a0)
    sw   t0, 0(a2)
    addi a0, a0, 4
    addi a2, a2, 4
    bltu a0, a1, 1b
    fence
    li   t0, ITCM
    jr   t0

    .balign 4
park:
    li   t1, PFIC_WAKEIP1
1:  lw   t0, 0(t1)
    andi t0, t0, -2          /* drop SHUTDOWN1, keep IP_RELOAD1 */
    beqz t0, 1b
    jr   t0
    .balign 4
park_end:
