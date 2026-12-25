/* pa_cold.h - the one way to mark cold code and cold const data (DATA/MEMORY_MAP.md rule 2).
 *
 *   PA_COLD       a function that is not hot: console handlers, print code, init, begin/verify, help.
 *                 Section .text.cold. V5F: runs from flash through the I-cache (ldscripts .flashcode).
 *                 Its string literals and switch tables land in .rodata.cold.* and go to flash with it.
 *   PA_COLD_DATA  a const object only cold code reads (descriptors, tables, text). V5F: flash.
 *
 * Never mark an interrupt handler, a task() body, or anything an interrupt or the per-frame path calls.
 * V3F: same, from flash without a cache (12-22): what a key press or the start runs. Host builds: empty.
 */
#pragma once
#if defined(__GNUC__)
#define PA_COLD      __attribute__((noinline, cold, section(".text.cold")))
#define PA_COLD_INL  __attribute__((noinline, cold, section(".text.cold.inl")))   /* for inline functions in headers */
#define PA_COLD_DATA __attribute__((section(".rodata.cold.data")))
#define PA_HOT       __attribute__((hot))   /* stays in RAM though only PA_COLD code calls it */
#else
#define PA_COLD
#define PA_COLD_INL
#define PA_COLD_DATA
#define PA_HOT
#endif
