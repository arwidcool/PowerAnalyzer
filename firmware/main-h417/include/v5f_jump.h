/* v5f_jump.h - put in front of every V5F source by platformio.ini: jumps through a register in their 4 byte form.
 *
 * Why (bench 2026-12-28, HW26-run-log 26.1451 on): the V5F core stops for good, or runs on with wrong registers, when an
 * interrupt meets a 2 byte jump through a register (c.jr, not ra or t0) with memory writes shortly before it. 14 instructions
 * alone do it, at any address, within seconds. The 4 byte form of the same jump never did, nor calls through a register or
 * returns [V]. The cause inside the core is not known. The compiler writes such a jump when the last thing a function does
 * is a call through a pointer, or for a jump table. tools/size_budget.py fails the build on any c.jr left in the image.
 * Changed this file? Raise PA_V5F_JUMP in platformio.ini, or the build does not see it. */
#if defined(Core_V5F) && !defined(__ASSEMBLER__) && !defined(PA_V5F_JUMP_H)
#define PA_V5F_JUMP_H
__asm(".macro jr reg:vararg\n"
      "\t.ifc \\reg,ra\n"   /* a return: safe, stays short */
      "\tret\n"
      "\t.else\n"
      "\t.option push\n"
      "\t.option norvc\n"
      "\tjalr\tzero, \\reg\n"
      "\t.option pop\n"
      "\t.endif\n"
      ".endm");
#endif
