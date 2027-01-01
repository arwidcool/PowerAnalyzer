/*
 * board/CalMath.h - the calibration arithmetic, header only and free of hardware so test/cal_test.cpp runs it on the PC.
 *
 * A map is y = x + x * dg / 2^24 + o  (dg = gain minus 1.0 in Q24, so all zero is the identity).
 * 64-bit products, no 64-bit division: a product is shifted, a quotient uses divQ24 (32-bit shift and subtract).
 * One exception, lerpRound(): the zero table's line in uV, by SoftDiv's shift and subtract.
 */
#pragma once

#include <stdint.h>

#include "fixmath.h"
#include "pa_cold.h"
#include "system/SoftDiv.h"

namespace CalMath {

constexpr int32_t kOne = 1 << 24;

struct Lin {
    int32_t dg;
    int32_t o;
};

/* floor(d * 2^24 / m), d < 2^30, 0 < m < 2^30 */
PA_COLD_INL inline uint32_t divQ24(uint32_t d, uint32_t m)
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

/* What has to be added to a reading x: a straight line and, on top of it, r[] between the points x[], rising. Over the last one r holds, under the first it goes on. */
struct Corr {
    int32_t        a, b;   /* b in Q24 */
    uint8_t        n;
    const int32_t *x;
    const int32_t *r;
};

PA_COLD_INL inline int32_t slopeQ24(int64_t xy, int64_t xx) { return (int32_t)(xy * 256 / ((xx >> 16) + 1)); }

/* e[]: what was missing at x[]. In: errors, out: what the best line leaves. Under least, the last digit
 * of the meter, or 15 ppm, which no meter on a bench tells for sure, it is the meter and not the unit */
PA_COLD_INL inline Corr corrOf(const int32_t *x, int32_t *e, uint8_t n, int32_t least)
{
    int64_t sx = 0, se = 0, xx = 0, xy = 0;
    for (uint8_t k = 0u; k < n; k++) {
        sx += x[k];
        se += e[k];
    }
    const int32_t mx = (int32_t)(sx / n), me = (int32_t)(se / n);
    for (uint8_t k = 0u; k < n; k++) {
        xx += (int64_t)(x[k] - mx) * (x[k] - mx);
        xy += (int64_t)(x[k] - mx) * (e[k] - me);
    }
    Corr c = {0, slopeQ24(xy, xx), n, x, e};
    c.a    = me - (int32_t)(((int64_t)mx * c.b) >> 24);
    for (uint8_t k = 0u; k < n; k++) {
        const int32_t d = e[k] - c.a - (int32_t)(((int64_t)x[k] * c.b) >> 24);
        const int32_t lim = x[k] >> 16 > least ? x[k] >> 16 : least;
        e[k]              = d <= lim && d >= -lim ? 0 : d;
    }
    return c;
}

PA_COLD_INL inline int32_t corrAt(const Corr &c, int32_t x)
{
    int32_t v = c.a + (int32_t)(((int64_t)x * c.b) >> 24);
    if (c.n != 0u) {
        uint8_t k = 1u;
        while (k < c.n && c.x[k] < x) {
            k++;
        }
        v += c.r[k - 1u] + (k < c.n ? (int32_t)((int64_t)(c.r[k] - c.r[k - 1u]) * (x - c.x[k - 1u]) / (c.x[k] - c.x[k - 1u])) : 0);
    }
    return v;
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

/* zero-load table: axis in mV, values in units; linear between points, flat outside; returns units */
inline int32_t zeroLoad(const uint16_t *axis, const int16_t *val, uint16_t n, uint32_t mv)
{
    if (n == 0u) {
        return 0;
    }
    uint16_t i = 0u;
    while (i + 1u < n && mv >= (uint32_t)axis[i + 1u]) {
        i++;
    }
    const int32_t  z0 = val[i];
    const uint32_t a0 = axis[i];
    if (i + 1u >= n || mv <= a0) {
        return z0;
    }
    const int32_t span = (int32_t)((uint32_t)axis[i + 1u] - a0);
    return z0 + ((int32_t)val[i + 1u] - z0) * (int32_t)(mv - a0) / span;
}

/* LOW's zero in nA at OUT+ in uV: coarse table (val x unit) and fine table (nA, may be nullptr) as one line between the
 * points, rounded. zeroLoad() cuts OUT+ to whole mV and the result to whole units: 16 nA steps and up to 10 nA per mV
 * where the board's own draw is steep, so the zero jumped with the last mV [V] 26.199. No line across segment 'jump'
 * (0xFFFF: none): its lower point holds, as before. */
/* dz * d / span, rounded, for d <= span. The product needs 64 bits (4.5 uA across 0.5 V in uV); divided without the
 * divide instruction (SoftDiv.h), about 12 steps. */
inline int32_t lerpRound(int32_t dz, uint32_t d, uint32_t span)
{
    if (span == 0u) {
        return 0;
    }
    uint64_t       rest;
    const uint64_t m = (uint64_t)(uint32_t)(dz < 0 ? -dz : dz) * d + span / 2u;
    const int32_t  q = (int32_t)SoftDiv::divMod64(m, span, rest);
    return dz < 0 ? -q : q;
}

/* What the line between two points leaves: sag at the middle, skew leaning it to the lower (+) or upper (-) point.
 * 0 on both points. d of span along the segment. */
inline int32_t archNa(int32_t sag, int32_t skew, uint32_t d, uint32_t span)
{
    const int32_t t = lerpRound(4096, d, span);            /* 0 to 4096 */
    const int32_t p = (4 * t * (4096 - t) + 2048) >> 12;   /* 4096 at the middle */
    return (sag * p + (((skew * p) >> 6) * (4096 - 2 * t) >> 6) + 2048) >> 12;
}

/* the line through two points (mV, nA), read outside them: the side of the bias jump the INA is still on. |zb - za| < 60 uA over 30 mV fits 32 bits */
inline int32_t lineNa(uint32_t mvA, int32_t za, uint32_t mvB, int32_t zb, uint32_t uv)
{
    const int32_t span = (int32_t)(mvB - mvA) * 1000;
    return span == 0 ? za : za + (zb - za) * ((int32_t)uv - (int32_t)(mvA * 1000u)) / span;
}

/* arch: sag and skew of each segment, in archUnit nA, or nullptr. */
inline int32_t zeroLoadNaUv(const uint16_t *axis, const int16_t *val, const int16_t *fine, int32_t unit, uint16_t n, uint16_t jump,
                            uint32_t uv, const int8_t *arch = nullptr, int32_t archUnit = 0)
{
    if (n == 0u) {
        return 0;
    }
    const uint32_t mv = Fix::div<1000u>(uv);
    uint16_t       i  = 0u;
    while (i + 1u < n && mv >= (uint32_t)axis[i + 1u]) {
        i++;
    }
    const int32_t  z0 = (int32_t)val[i] * unit + (fine ? fine[i] : 0);
    const uint32_t a0 = (uint32_t)axis[i] * 1000u;
    if (i + 1u >= n || uv <= a0 || i == jump) {
        return z0;
    }
    const int32_t z1 = (int32_t)val[i + 1u] * unit + (fine ? fine[i + 1u] : 0);
    const uint32_t span = ((uint32_t)axis[i + 1u] - axis[i]) * 1000u;
    return z0 + lerpRound(z1 - z0, uv - a0, span) +
           (arch ? archNa(arch[2u * i] * archUnit, arch[2u * i + 1u] * archUnit, uv - a0, span) : 0);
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
