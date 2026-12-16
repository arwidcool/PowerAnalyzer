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

/* table over the DAC code, one point per 2^shift codes: linear between points, flat past the end */
inline int32_t codeTab(const int16_t *t, uint32_t n, uint32_t shift, uint32_t code)
{
    const uint32_t k = code >> shift;
    if (k + 1u >= n) {
        return t[n - 1u];
    }
    const int32_t f = (int32_t)(code & ((1u << shift) - 1u));
    return t[k] + ((((int32_t)t[k + 1u] - t[k]) * f + (1 << (shift - 1u))) >> shift);
}

/* the lowest code whose output is not under want. out(code) rises with the code; near is a first guess; stepUv = one code.
 * At most 4 coarse and 16 single steps. */
template <typename F>
inline uint32_t codeUp(F out, int32_t want, uint32_t near, int32_t stepUv, uint32_t maxCode)
{
    int32_t c = (int32_t)near;
    for (uint8_t i = 0u; i < 4u; i++) {
        const int32_t d = (want - out((uint32_t)c)) / stepUv;
        if (d == 0) {
            break;
        }
        c += d;
        c = c < 0 ? 0 : (c > (int32_t)maxCode ? (int32_t)maxCode : c);
    }
    for (uint8_t i = 0u; i < 8u && c > 0 && out((uint32_t)c - 1u) >= want; i++) {
        c--;
    }
    for (uint8_t i = 0u; i < 8u && c < (int32_t)maxCode && out((uint32_t)c) < want; i++) {
        c++;
    }
    return (uint32_t)c;
}

/* output correction: DAC codes to move for a mean err uV from the asked voltage. 0 between lo and hi. */
inline int32_t trimCodes(int32_t err, int32_t aim, int32_t lo, int32_t hi, int32_t codeUv)
{
    if (err >= lo && err <= hi) {
        return 0;
    }
    const int32_t d = aim - err;
    return (d + (d < 0 ? -codeUv / 2 : codeUv / 2)) / codeUv;
}

}  // namespace CalMath
