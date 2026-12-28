/*
 * board/Gates.h - which gate resistors are fitted: R108, R107 = 470 k, 220 k (old) or 4.7 k, 220 R (new). A saved setting
 * (Settings::kNewParts), taken over with the output off only. The rules for each: board/FastRange.h, RangeCmp.cpp.
 */
#pragma once

namespace Gates {

extern volatile bool g_fast;                       /* RangeCmp.cpp writes it */
inline bool fast() { return g_fast; }              /* new parts */

}  // namespace Gates
