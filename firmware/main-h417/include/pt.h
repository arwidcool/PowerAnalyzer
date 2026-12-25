/* pt.h - resumable functions (protothreads) for code that must never wait (AGENTS.md MAIN RULE).
 *
 * A function written top to bottom returns at PT_WAIT while its condition is false and goes on from that line at the
 * next call. It returns true once it reached PT_END or PT_EXIT. State that lives over a wait must be static or a
 * member; plain locals do not keep their value. A function holds one Pt; a caller starts a sub-function with
 * PT_CALL, which zeroes the sub's Pt and waits until it returns true.
 */
#pragma once

#include <stdint.h>

struct Pt {
    uint16_t pc;
};

// clang-format off
#define PT_BEGIN(pt)          switch ((pt).pc) { case 0:;
#define PT_WAIT(pt, c)        do { (pt).pc = (uint16_t)__LINE__; [[fallthrough]]; case __LINE__:; if (!(c)) { return false; } } while (0)
#define PT_END(pt)            } (pt).pc = 0; return true;
#define PT_EXIT(pt)           do { (pt).pc = 0; return true; } while (0)
#define PT_CALL(pt, spt, call) do { (spt).pc = 0; PT_WAIT(pt, (call)); } while (0)
#define PT_YIELD(pt)          do { (pt).pc = (uint16_t)__LINE__; return false; case __LINE__:; } while (0)
// clang-format on
