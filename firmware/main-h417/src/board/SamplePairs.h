/*
 * board/SamplePairs.h - the reader's short way for plain samples: a current sample and an OUT+ or second current one a turn, straight from the
 * rings. Acq's process() gives the same numbers one sample at a time and still takes everything else: pauses, range
 * changes, single reads, codes out of range. Every sample is counted, none is changed.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

namespace SamplePairs {

#if defined(__GNUC__)
typedef uint32_t __attribute__((may_alias)) W32;
typedef uint16_t __attribute__((may_alias)) W16;
#else
typedef uint32_t W32;
typedef uint16_t W16;
#endif

constexpr uint32_t kMost = 420u;   /* pairs in one call: every sum below holds that many, 840 current samples at most */

struct Chan {
    uint16_t ref, mn, mx;
    int32_t  sum;    /* of code - ref */
    uint64_t sum2;   /* of (code - ref)^2 */
};

struct Work {
    const uint16_t *tx, *rx;   /* CFG words and codes of the first pair, both at an even place */
    uint8_t        *flags;
    uint32_t        words;     /* what a pair of CFG words must be: current, OUT+ ... */
    uint32_t        both;      /* ... or current twice */
    uint32_t        nv;        /* out: pairs with OUT+ */
    uint32_t        tags;      /* the two flag bytes of a pair */
    bool            low;       /* current channel IN0: nA = uV / 4, each sample cut toward 0 */
    Chan            i, v;
    uint16_t        prev, high;   /* OUT+: the sample before, the highest level two neighbours both reached */
    int32_t         cur;       /* sum of uV over INA_REF, IN0: of nA */
};

static_assert(CFG_VREF_UV == 2500000u && CFG_ADC_BITS == 16u && CFG_ACQ_SAT_CODE < 65536u, "uvOf");
/* code x 2500000 >> 16 in 32 bits: 2500000 = 32 x (65536 + 12589) */
inline uint32_t uvOf(uint32_t code) { return (code << 5) + ((code * 12589u) >> 11); }

/* Pairs done: up to n (at most kMost), fewer at the first pair that is not plain. */
inline uint32_t run(Work &w, uint32_t n)
{
    const W32     *tx = reinterpret_cast<const W32 *>(w.tx), *rx = reinterpret_cast<const W32 *>(w.rx);
    const W32     *const end = rx + n;
    W16           *fl = reinterpret_cast<W16 *>(w.flags);
    const uint32_t words = w.words, twice = w.both, tag2 = (w.tags & 0xFFu) * 0x101u, cut = w.low ? 3u : 0u, sh = w.low ? 2u : 0u, iref = w.i.ref, vref = w.v.ref;
    uint32_t       imn = w.i.mn, imx = w.i.mx, vmn = w.v.mn, vmx = w.v.mx, prev = w.prev, high = w.high;
    int32_t        is = 0, vs = 0, cur = 0;
    uint64_t       is2 = 0u, vs2 = 0u;
    uint32_t       nv  = 0u;
    while (rx != end) {
        const uint32_t two = *rx, c = two & 0xFFFFu, v = two >> 16;
        const uint32_t word = *tx;
        if ((word != words && word != twice) || c >= CFG_ACQ_SAT_CODE) {
            break;
        }
        if (word == twice) {
            if (v >= CFG_ACQ_SAT_CODE) {
                break;
            }
            *fl++ = (W16)tag2;
            const int32_t d2 = (int32_t)(v - iref);
            is += d2;
            is2 += (uint32_t)d2 * (uint32_t)d2;
            imn = v < imn ? v : imn;
            imx = v > imx ? v : imx;
            const int32_t u2 = (int32_t)uvOf(v) - (int32_t)CFG_INA_REF_UV;
            cur += (int32_t)(u2 + (int32_t)((uint32_t)(u2 >> 31) & cut)) >> sh;
        } else {
            *fl++ = (W16)w.tags;
            const int32_t dv = (int32_t)(v - vref);
            vs += dv;
            vs2 += (uint32_t)dv * (uint32_t)dv;
            vmn = v < vmn ? v : vmn;
            vmx = v > vmx ? v : vmx;
            const uint32_t both = v < prev ? v : prev;
            high = both > high ? both : high;
            prev = v;
            nv++;
        }
        tx++;
        rx++;
        const int32_t di = (int32_t)(c - iref);
        is += di;
        is2 += (uint32_t)di * (uint32_t)di;   /* under 2^32 */
        imn = c < imn ? c : imn;
        imx = c > imx ? c : imx;
        const int32_t uv = (int32_t)uvOf(c) - (int32_t)CFG_INA_REF_UV;
        cur += (int32_t)(uv + (int32_t)((uint32_t)(uv >> 31) & cut)) >> sh;
    }
    w.i.mn = (uint16_t)imn;
    w.i.mx = (uint16_t)imx;
    w.v.mn = (uint16_t)vmn;
    w.v.mx = (uint16_t)vmx;
    w.i.sum  = is;
    w.v.sum  = vs;
    w.i.sum2 = is2;
    w.v.sum2 = vs2;
    w.prev = (uint16_t)prev;
    w.high = (uint16_t)high;
    w.cur  = cur;
    w.nv   = nv;
    return (uint32_t)(rx - reinterpret_cast<const W32 *>(w.rx));
}

}  // namespace SamplePairs
