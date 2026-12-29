/*
 * board/CapList.h - what the unit takes off its samples, as bytes in the header of a stream frame, from byte 92 on. The codes stay as
 * measured. Read by app/crates/pa-proto (`Taken`). An older reader goes by hdrBytes and does not see it. Little-endian:
 *   0  steps done: 1 bend, 2 capacitor. Never 0
 *   1  us from the start of the first bin to the first sample
 *   2  n, bins with a value     3  shift     4  us of a bin
 *   5, 6  a switch-off: the last bin with a value, and how many of its us have it. 255: none     7  0
 *   8  i32, i32  bend, nA
 *   16 8 bytes, a bit for each bin, lowest first: from its middle to that of the next one the value lies on a line. 0: it steps between them
 *   24 n times: i24 value, then zeros to a multiple of 4
 * A sample is at the first bin's start + its place + the pauses its marks tell, in us. Current = reading + corrNa + bend - value x 8 nA << shift.
 */
#pragma once

#include "board/CapCurrent.h"

namespace CapList {

constexpr uint32_t kHead = 24u;
constexpr uint32_t kMost = (kHead + 3u * CapCurrent::kList + 3u) & ~3u;

inline uint32_t size(const CapCurrent::Out &o) { return (kHead + 3u * o.n + 3u) & ~3u; }

inline uint32_t put(const CapCurrent::Out &o, uint8_t *b)
{
    const uint32_t n = size(o);
    b[0] = o.did;
    b[1] = o.phase;
    b[2] = o.n;
    b[3] = o.shift;
    b[4] = (uint8_t)CapCurrent::kBinUs;
    b[5] = o.endBin;
    b[6] = o.endUs;
    b[7] = 0u;
    memcpy(b + 8, o.bend, 8u);
    memcpy(b + 16, o.join, 8u);
    memcpy(b + kHead, o.v, 3u * o.n);
    for (uint32_t k = kHead + 3u * o.n; k < n; k++) {
        b[k] = 0u;
    }
    return n;
}

}  // namespace CapList
