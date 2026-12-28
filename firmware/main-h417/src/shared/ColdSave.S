/*
 * ColdSave.S - the register save and restore of -msave-restore, once more for the code that runs from flash.
 * The library's own lies in RAM: from flash each use of it is a far call of 8 B, from here a near one of 4 B.
 * The same steps as __riscv_save_N and __riscv_restore_N of libgcc. tools/near_calls.py sends cold code here.
 */
    .section .text.cold.save,"ax",@progbits
    .align 1

    .global __cold_save_12
    .type __cold_save_12, @function
__cold_save_12:
    addi sp, sp, -64
    li   t1, 0
    sw   s11, 12(sp)
    j    1f

    .global __cold_save_11, __cold_save_10, __cold_save_9, __cold_save_8
    .type __cold_save_8, @function
__cold_save_11:
__cold_save_10:
__cold_save_9:
__cold_save_8:
    addi sp, sp, -64
    li   t1, -16
1:  sw   s10, 16(sp)
    sw   s9, 20(sp)
    sw   s8, 24(sp)
    sw   s7, 28(sp)
    j    2f

    .global __cold_save_7, __cold_save_6, __cold_save_5, __cold_save_4
    .type __cold_save_4, @function
__cold_save_7:
__cold_save_6:
__cold_save_5:
__cold_save_4:
    addi sp, sp, -64
    li   t1, -32
2:  sw   s6, 32(sp)
    sw   s5, 36(sp)
    sw   s4, 40(sp)
    sw   s3, 44(sp)
    sw   s2, 48(sp)
    sw   s1, 52(sp)
    sw   s0, 56(sp)
    sw   ra, 60(sp)
    sub  sp, sp, t1
    jr   t0

    .global __cold_save_3, __cold_save_2, __cold_save_1, __cold_save_0
    .type __cold_save_0, @function
__cold_save_3:
__cold_save_2:
__cold_save_1:
__cold_save_0:
    addi sp, sp, -16
    sw   s2, 0(sp)
    sw   s1, 4(sp)
    sw   s0, 8(sp)
    sw   ra, 12(sp)
    jr   t0

    .global __cold_restore_12
    .type __cold_restore_12, @function
__cold_restore_12:
    lw   s11, 12(sp)
    addi sp, sp, 16

    .global __cold_restore_11, __cold_restore_10, __cold_restore_9, __cold_restore_8
    .type __cold_restore_8, @function
__cold_restore_11:
__cold_restore_10:
__cold_restore_9:
__cold_restore_8:
    lw   s10, 0(sp)
    lw   s9, 4(sp)
    lw   s8, 8(sp)
    lw   s7, 12(sp)
    addi sp, sp, 16

    .global __cold_restore_7, __cold_restore_6, __cold_restore_5, __cold_restore_4
    .type __cold_restore_4, @function
__cold_restore_7:
__cold_restore_6:
__cold_restore_5:
__cold_restore_4:
    lw   s6, 0(sp)
    lw   s5, 4(sp)
    lw   s4, 8(sp)
    lw   s3, 12(sp)
    addi sp, sp, 16

    .global __cold_restore_3, __cold_restore_2, __cold_restore_1, __cold_restore_0
    .type __cold_restore_0, @function
__cold_restore_3:
__cold_restore_2:
__cold_restore_1:
__cold_restore_0:
    lw   s2, 0(sp)
    lw   s1, 4(sp)
    lw   s0, 8(sp)
    lw   ra, 12(sp)
    addi sp, sp, 16
    ret
