/*
 * start.S - reset entry at flash 0. Hart 0 (V3F) copies the loader to RAM and runs it there: no flash may be read
 * while it is erased or programmed. loaderPick() (Loader.cpp, still from flash) says which loader: this one, or a newer
 * confirmed one at BOOT_LDR2_ADDR. After any reset but power-on hart 1 (V5F) starts here too (RM 4.7.5.52): it
 * waits in its own ITCM, so it fetches no flash either, until V3F gives it a start address.
 */
#include "boot_map.h"

    .equ PFIC_WAKEIP1, 0xE000E724
    .equ ITCM,         0x200A0000

    .option norelax          /* gp is not set yet: the linker must not address through it (12-26: .bss not cleared) */
    .section .start,"ax",@progbits
    .global loader_start
loader_start:
    .option push
    .option norvc
    j    1f
    .option pop
    .word BOOT_LDR_MAGIC     /* at 0x4 and 0x8: the firmware reads the first loader's version here */
    .word BOOT_LDR_VERSION
1:  csrr t0, mhartid
    bnez t0, other_hart

    la   sp, _stack_top
    call loaderPick          /* a0 = the second loader's head, 0 = this loader */
    mv   a5, a0
    la   a1, _ram_start
    beqz a0, 1f
    lw   a2, 8(a0)           /* bytes of its RAM image */
    lw   a4, 12(a0)          /* end of its .bss */
    lw   a3, 16(a0)          /* its loaderEntry */
    add  a2, a2, a1
    addi a0, a0, 256
    j    2f
1:  la   a0, _ram_lma
    la   a2, _ram_end
    la   a4, _bss_end
    la   a3, loaderEntry
2:  lw   t0, 0(a0)
    sw   t0, 0(a1)
    addi a0, a0, 4
    addi a1, a1, 4
    bltu a1, a2, 2b
3:  bgeu a1, a4, 4f
    sw   zero, 0(a1)
    addi a1, a1, 4
    j    3b
4:  mv   a0, a5
    jr   a3                  /* loaderEntry(head) */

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

    .section .text.entry,"ax",@progbits
    .global loaderEntry
loaderEntry:                 /* in each loader's own RAM image: its own gp */
    la   gp, __global_pointer$
    tail loaderMain
    .section .start,"ax",@progbits

    .balign 4
park:
    li   t1, PFIC_WAKEIP1
1:  lw   t0, 0(t1)
    andi t0, t0, -2          /* drop SHUTDOWN1, keep IP_RELOAD1 */
    beqz t0, 1b
    jr   t0
    .balign 4
park_end:
