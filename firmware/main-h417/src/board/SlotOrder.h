/*
 * board/SlotOrder.h - which ADC frames read OUT+, and the CFG words of the frames to come. PORTABLE: test/order_test.cpp.
 *
 * 1 MSPS: 50 frames, OUT+ in ten odd ones, five gaps of 4 us, then five of 6 us. The pre-regulator's ripple (1.10 MHz [V]
 * records of 12-24) is 0.4 or 0.6 of a period further at each: five readings in a row see all five parts of it, and its mean
 * is gone. With 4 and 6 us in turns they saw two parts, and the rest was a slow wobble of 0.5 to 1 mV.
 * Every even frame is current: the range trip copies those. 800 kSPS: current and OUT+ in turns.
 */
#pragma once

#include <stdint.h>

#include "board/SamplePairs.h"
#include "board_config.h"
#include "fixmath.h"

namespace SlotOrder {

constexpr uint32_t kPairs = CFG_ACQ_FIVE ? 25u : 16u;         /* the order repeats after this many pairs of frames */
constexpr uint32_t kVolt  = CFG_ACQ_FIVE ? 0x492555u : 0xFFFFu;   /* bit k: the odd frame of pair k reads OUT+. 0 2 4 6 8 10 13 16 19 22 */
constexpr uint32_t kAll   = (1u << kPairs) - 1u;
constexpr uint32_t kBehind = (2u * CFG_ACQ_FILL_AHEAD / (2u * kPairs) + 1u) * 2u * kPairs;   /* whole orders, more than a plan is ever taken back */

constexpr uint32_t volts()   /* OUT+ frames in one order */
{
    uint32_t n = 0u;
    for (uint32_t k = 0u; k < kPairs; k++) {
        n += kVolt >> k & 1u;
    }
    return n;
}
static_assert(volts() * CFG_ACQ_SPS == (CFG_ACQ_SPS - CFG_ACQ_I_SPS) * 2u * kPairs, "OUT+ samples a second");

/* The fewest frames in a row that hold n OUT+ frames, wherever they start. */
constexpr uint32_t span(uint32_t n)
{
    uint32_t most = 0u;
    for (uint32_t from = 0u; from < 2u * kPairs; from++) {
        uint32_t f = from, left = n;
        for (; left != 0u; f++) {
            left -= (f & 1u) != 0u && (kVolt >> (f / 2u % kPairs) & 1u) != 0u ? 1u : 0u;
        }
        most = f - from > most ? f - from : most;
    }
    return most;
}

/* Frame numbers wrap at 2^32, which is no whole number of orders: the place counts from 'base', the first frame of an
 * order that is always close behind. */
struct Plan {
    uint32_t to;     /* planned up to this frame */
    uint32_t base;
    uint32_t late;   /* frames sent before they were planned */
};

inline bool before(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }
inline uint32_t turn(uint32_t m, uint32_t n) { return (m >> n | m << (kPairs - n)) & kAll; }   /* n pairs on, up to a whole order */

/* From the frontier (never closer than the guard to frame tx, the next one out) at most 'most' frames on, up to
 * CFG_ACQ_FILL_AHEAD ahead. ring: CFG_ACQ_RING words, 4-byte aligned. */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
inline void fill(uint16_t *ring, Plan &s, uint32_t tx, uint32_t most, uint16_t wi, uint16_t wv)
{
    constexpr uint32_t kMask = CFG_ACQ_RING - 1u;
    uint32_t           f     = s.to;
    if (before(f, tx + CFG_ACQ_FILL_GUARD)) {
        s.late += before(f, tx) ? tx - f : 0u;   /* sent with the plan of the last lap */
        f = tx + CFG_ACQ_FILL_GUARD;
    }
    const uint32_t all = tx + CFG_ACQ_FILL_AHEAD;
    const uint32_t to  = before(f + most, all) ? f + most : all;
    if (!before(f, to)) {
        return;
    }
    const uint32_t q = (f - s.base) >> 1, p = q - kPairs * Fix::div<kPairs>(q);
    s.base     = (f & ~1u) - 2u * p - kBehind;
    uint32_t m = turn(kVolt, p);   /* bit 0: this pair */
    if ((f & 1u) != 0u) {
        ring[f & kMask] = (m & 1u) != 0u ? wv : wi;
        m = turn(m, 1u);
        f++;
    }
    const uint32_t one = (uint32_t)wi << 16 | wi, other = (uint32_t)(uint16_t)(wi ^ wv) << 16;
    for (uint32_t left = (to - f) >> 1; left != 0u;) {   /* two frames a write, up to the ring's end or a whole order */
        const uint32_t at = f & kMask, room = (CFG_ACQ_RING - at) >> 1;
        uint32_t       n  = left < kPairs ? left : kPairs;
        n = n < room ? n : room;
        SamplePairs::W32       *w   = reinterpret_cast<SamplePairs::W32 *>(&ring[at]);
        SamplePairs::W32 *const end = w + n;
        uint32_t                b   = m;
        do {
            *w++ = one ^ (other & (0u - (b & 1u)));
            b >>= 1;
        } while (w != end);
        f += 2u * n;
        left -= n;
        if (left != 0u) {
            m = turn(m, n);
        }
    }
    if (f != to) {
        ring[f & kMask] = wi;
    }
    s.to = to;
}

}  // namespace SlotOrder
