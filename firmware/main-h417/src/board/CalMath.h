/*
 * board/CalMath.h - the calibration arithmetic, header only and free of hardware so test/cal_test.cpp runs it on the PC.
 *
 * A map is y = x + x * dg / 2^24 + o  (dg = gain minus 1.0 in Q24, so all zero is the identity).
 * 64-bit products, no 64-bit division: a product is shifted, a quotient uses divQ24 (32-bit shift and subtract).
 */
#pragma once

#include <stdint.h>

namespace CalMath {

constexpr int32_t kOne = 1 << 24;

struct Lin {
    int32_t dg;
    int32_t o;
};

/* floor(d * 2^24 / m), d < 2^30, 0 < m < 2^30 */
inline uint32_t divQ24(uint32_t d, uint32_t m)
{
    uint32_t q = d / m, r = d % m;
    for (uint8_t i = 0; i < 24u; i++) {   /* 24 steps of arithmetic, not a wait */
        r <<= 1;
        q <<= 1;
        if (r >= m) {
            r -= m;
            q |= 1u;
        }
    }
    return q;
}

inline int32_t lin(const Lin &l, int32_t x) { return x + (int32_t)(((int64_t)x * l.dg + (1 << 23)) >> 24) + l.o; }

/* the line through (x0, y0) and (x1, y1); false = the points are too close, cross, or the gain is out of 0.25 .. 4 */
inline bool fit(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Lin &out)
{
    const int32_t dx = x1 - x0, dy = y1 - y0;
    if (dx == 0 || dy == 0 || (dx < 0) != (dy < 0)) {
        return false;
    }
    const uint32_t adx = (uint32_t)(dx < 0 ? -dx : dx), ady = (uint32_t)(dy < 0 ? -dy : dy);
    if (adx >= (1u << 30) || ady >= (1u << 30) || ady / adx >= 4u || adx / ady >= 4u) {
        return false;
    }
    out.dg = (int32_t)divQ24(ady, adx) - kOne;
    out.o  = y0 - x0 - (int32_t)(((int64_t)x0 * out.dg + (1 << 23)) >> 24);
    return true;
}

/* x = y / g - o / g */
inline Lin inverse(const Lin &l)
{
    const int32_t ginv = (int32_t)divQ24((uint32_t)kOne, (uint32_t)(kOne + l.dg));
    return Lin{ginv - kOne, -(int32_t)(((int64_t)l.o * ginv + (1 << 23)) >> 24)};
}

/* ISET: nominal[k] asked gave nominal[k] + dev[k] measured. seg[k] = slope minus 1.0 of asked per measured, k 0..3 */
inline void isetSegments(const uint32_t *nominal, const int32_t *dev, int32_t *seg)
{
    for (uint8_t k = 0; k < 4u; k++) {
        const int32_t dm = (int32_t)nominal[k + 1] + dev[k + 1] - (int32_t)nominal[k] - dev[k];
        const int32_t dr = (int32_t)nominal[k + 1] - (int32_t)nominal[k];
        seg[k] = dm > 0 ? (int32_t)divQ24((uint32_t)dr, (uint32_t)dm) - kOne : 0;
    }
}

/* what to ask for to measure wantUa; extrapolates past both ends along the end segments; never negative */
inline uint32_t isetReq(const uint32_t *nominal, const int32_t *dev, const int32_t *seg, uint32_t wantUa)
{
    const int32_t w = (int32_t)wantUa;
    uint8_t       k = 0u;
    while (k < 3u && w > (int32_t)nominal[k + 1u] + dev[k + 1u]) {
        k++;
    }
    const int32_t d   = w - (int32_t)nominal[k] - dev[k];   /* from the measured point */
    const int32_t req = (int32_t)nominal[k] + d + (int32_t)(((int64_t)d * seg[k] + (1 << 23)) >> 24);
    return req < 0 ? 0u : (uint32_t)req;
}

/* zero-load table: axis in 10 mV, values in units; linear between points, flat outside; returns units */
inline int32_t zeroLoad(const uint16_t *axis, const int16_t *val, uint16_t n, uint32_t mv)
{
    if (n == 0u) {
        return 0;
    }
    uint16_t i = 0u;
    while (i + 1u < n && mv >= (uint32_t)axis[i + 1u] * 10u) {
        i++;
    }
    const int32_t  z0 = val[i];
    const uint32_t a0 = (uint32_t)axis[i] * 10u;
    if (i + 1u >= n || mv <= a0) {
        return z0;
    }
    const int32_t span = (int32_t)((uint32_t)axis[i + 1u] * 10u - a0);
    return z0 + ((int32_t)val[i + 1u] - z0) * (int32_t)(mv - a0) / span;
}

}  // namespace CalMath
