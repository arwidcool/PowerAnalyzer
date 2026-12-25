/*
 * net/RxRing.h - the next frame in a receive ring whose frames may take several small buffers. Pure: test/rxring_test.cpp.
 */
#pragma once

#include <stdint.h>

namespace RxRing {

constexpr uint32_t kOwn = 1u << 31, kErr = 1u << 15, kFirst = 1u << 9, kLast = 1u << 8;   /* RM 31, RDES0 */

struct Next {
    uint8_t  bufs;   /* give this many back. 0 = no whole frame yet */
    uint16_t n;      /* its length with the CRC, 0 = damaged or cut short: only given back */
};

/* st(k): status of the k-th buffer from the oldest one on. span: buffers of the longest frame, size: bytes in one. */
template <typename Status> inline Next next(Status st, uint32_t span, uint32_t size)
{
    uint32_t m = 0u;
    for (;;) {
        const uint32_t s = st(m);
        if (s & kOwn) {
            return {0u, 0u};   /* not all in yet */
        }
        if (m != 0u && (s & kFirst)) {
            return {(uint8_t)m, 0u};   /* a new frame begins: the one before it never got its end */
        }
        m++;
        if (s & kLast) {
            const uint32_t n = (s >> 16) & 0x3FFFu;
            const bool     ok = !(s & kErr) && (st(0u) & kFirst) && n > 18u && n <= m * size;
            return {(uint8_t)m, ok ? (uint16_t)n : (uint16_t)0u};
        }
        if (m >= span) {
            return {(uint8_t)m, 0u};   /* longer than any frame of ours */
        }
    }
}

}  // namespace RxRing
