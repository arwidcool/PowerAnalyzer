/*
 * board/CapList.h - what the unit takes off its samples, as bytes in the header of a stream frame, from byte 92 on. The codes stay as
 * measured. Read by app/crates/pa-proto (`Taken`). An older reader goes by hdrBytes and does not see it. Little-endian:
 *   0  steps done: 1 bend, 2 capacitor. Never 0
 *   1  us from the start of the first 20 us bin to the first sample
 *   2  n, bins with a value     3  shift     4, 5  first and last bin of a curve, 255 and 0 for none
 *   6  ends     7  0
 *   8  i32, i32  bend, nA
 *   16 kEnds times: u8 bin, u8 us, i24 value, 0: the samples of that bin in its first us take the value
 *   34 n times: i24 value, then zeros to a multiple of 4
 * A sample is at first bin's start + its place + the pauses its marks tell, in us; 20 us a bin. Current = reading + corrNa + bend - value
 * x 8 nA << shift. On a curve the value lies on the line between the middles of the bins.
 */
#pragma once

#include "board/CapCurrent.h"

namespace CapList {

constexpr uint32_t kHead = 16u + 6u * CapCurrent::kEnds;
constexpr uint32_t kMost = (kHead + 3u * CapCurrent::kFrameBins + 3u) & ~3u;

inline uint32_t size(const CapCurrent::Out &o) { return (kHead + 3u * o.n + 3u) & ~3u; }

inline uint32_t put(const CapCurrent::Out &o, uint8_t *b)
{
    const uint32_t n = size(o);
    b[0] = o.did;
    b[1] = o.phase;
    b[2] = o.n;
    b[3] = o.shift;
    b[4] = o.curve[0];
    b[5] = o.curve[1];
    b[6] = o.ends;
    b[7] = 0u;
    memcpy(b + 8, o.bend, 8u);
    for (uint32_t k = 0u; k < CapCurrent::kEnds; k++) {
        b[16u + 6u * k] = o.end[k].bin;
        b[17u + 6u * k] = o.end[k].us;
        memcpy(b + 18u + 6u * k, o.end[k].v, 3u);
        b[21u + 6u * k] = 0u;
    }
    memcpy(b + kHead, o.v, 3u * o.n);
    for (uint32_t k = kHead + 3u * o.n; k < n; k++) {
        b[k] = 0u;
    }
    return n;
}

}  // namespace CapList
