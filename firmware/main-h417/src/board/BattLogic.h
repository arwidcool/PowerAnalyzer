/*
 * board/BattLogic.h - battery emulation: charge counting, the curve and the resistance. PORTABLE, no hardware:
 * test/batt_test.cpp runs this code against a model of the output with every load and capacitor it is made for.
 *
 * Set voltage = curve(charge left) - resistance x current, never under 0, never over the ceiling given to step().
 * The charge counts the mean of every current sample times the time it covers: a pulse of any length is in it.
 * The resistance term uses the current through one low-pass, tau = max(CFG_BATT_TAU_MIN_US, R x CFG_BATT_C_UF / 2):
 * a DUT capacitor makes the current follow dV/dt, and R x C over tau is that loop's gain (docs/history/app/BUILD-C-REPORT.md).
 *
 * Units: charge in 1024 fC (nA x us / 1024), voltages in uV, resistance in uOhm, current in nA. No 64-bit division.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

namespace BattLogic {

constexpr uint8_t kPoints = 21u;   /* 0, 5 ... 100 % */
constexpr uint64_t kUnitPerUah = 3515625000ull;   /* 3.6e12 fC / 1024 */

/* High 64 bits of a x b */
inline uint64_t mulHi(uint64_t a, uint64_t b)
{
    const uint64_t al = (uint32_t)a, ah = a >> 32, bl = (uint32_t)b, bh = b >> 32;
    const uint64_t m  = ah * bl + ((al * bl) >> 32);
    return ah * bh + (m >> 32) + ((al * bh + (uint32_t)m) >> 32);
}

/* a / b as a fraction x 2^32, a <= b, b != 0: long division, 32 steps. Not every pass: only for a reading or a start. */
inline uint64_t fracQ32(uint64_t a, uint64_t b)
{
    uint64_t q = 0u;
    if (a >= b) {
        return 1ull << 32;
    }
    for (uint8_t i = 0; i < 32u; i++) {
        a <<= 1;
        q <<= 1;
        if (a >= b) {
            a -= b;
            q |= 1u;
        }
    }
    return q;
}

/* v x f / 2^32, f <= 2^32 */
inline uint64_t scaleQ32(uint64_t v, uint64_t f) { return (v >> 32) * f + (((v & 0xFFFFFFFFu) * f) >> 32); }

struct Pack {
    uint32_t uv[kPoints];   /* no-load voltage, rising */
    uint32_t capUah;
    uint32_t resUohm;
    uint32_t cutUv;
    uint8_t  speed;         /* 1, 10, 100 */
    bool     curve;         /* uv[] was set */
};

/* The points rise (equal is allowed) and stay in range */
inline bool curveOk(const uint32_t *uv, uint32_t maxUv)
{
    for (uint8_t i = 0; i < kPoints; i++) {
        if (uv[i] > maxUv || (i != 0u && uv[i] < uv[i - 1u])) {
            return false;
        }
    }
    return uv[kPoints - 1u] != 0u;
}

inline uint32_t tauUs(uint32_t resUohm)
{
    const uint32_t t = (uint32_t)(((uint64_t)resUohm * (CFG_BATT_C_UF / 2u) * 4295u) >> 32);   /* uOhm x uF = 1e-6 us; 4295 = 2^32 / 1e6 */
    return t < CFG_BATT_TAU_MIN_US ? CFG_BATT_TAU_MIN_US : t;
}

struct Batt {
    uint64_t full = 0u;      /* whole pack */
    uint64_t left = 0u;
    uint64_t used = 0u;      /* taken out since the start */
    int64_t  rem  = 0;       /* fC not counted yet. Under 0: noise around a zero load, it averages out here */
    uint8_t  shift = 0u;     /* full >> shift fits 32 bits ... */
    uint32_t recip = 0u;     /* ... and 2^63 / it, over 2^31 */
    int64_t  filt = 0;       /* current after the low-pass, nA x 256 */
    uint32_t tau  = CFG_BATT_TAU_MIN_US;
    uint32_t lowUs = 0u;     /* under the cut-off voltage this long */
    uint32_t openUv = 0u, setUv = 0u, dropUv = 0u, maxDropUv = 0u;

    void capacity(uint32_t uah)
    {
        full  = (uint64_t)uah * kUnitPerUah;
        shift = 0u;
        while ((full >> shift) > 0xFFFFFFFFull) {
            shift++;
        }
        uint64_t       q = 0u, r = 1u;             /* 2^63 / d, d = full >> shift, 2^31 <= d < 2^32 for any pack */
        const uint32_t d = (uint32_t)(full >> shift);
        for (uint8_t i = 0; i < 63u; i++) {
            r <<= 1;
            q <<= 1;
            if (r >= d) {
                r -= d;
                q |= 1u;
            }
        }
        recip = q > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)q;
    }

    /* soc: % x 1e6 */
    PA_COLD_INL void charge(uint32_t soc)
    {
        soc  = soc > 100000000u ? 100000000u : soc;
        left = soc == 100000000u ? full : scaleQ32(full, ((uint64_t)soc * 46116860184ull) >> 30);   /* 2^62 / 1e8 */
    }

    PA_COLD_INL uint32_t soc() const   /* % x 1e6 */
    {
        return full == 0u ? 0u : (uint32_t)((fracQ32(left, full) * 100000000ull + (1ull << 31)) >> 32);
    }
    uint32_t usedUah() const
    {
        const uint64_t u = mulHi(used, 5247073869ull);   /* 2^64 / kUnitPerUah */
        return u > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)u;
    }

    PA_COLD_INL uint32_t noLoadUv(const Pack &p) const
    {
        if (left >= full) {
            return p.uv[kPoints - 1u];
        }
        const uint64_t pos = ((uint64_t)(uint32_t)(left >> shift) * recip) >> 31;   /* x 2^32 */
        const uint64_t at  = (pos > 0xFFFFFFFFull ? 0xFFFFFFFFull : pos) * (kPoints - 1u);
        const uint32_t k = (uint32_t)(at >> 32), f = (uint32_t)at;
        return p.uv[k] + (uint32_t)(((uint64_t)(p.uv[k + 1u] - p.uv[k]) * f) >> 32);
    }

    PA_COLD_INL void start(const Pack &p, uint32_t soc)
    {
        capacity(p.capUah);
        charge(soc);
        used = 0u;
        rem  = 0;
        filt = 0;
        lowUs = 0u;
        dropUv = maxDropUv = 0u;
        tau    = tauUs(p.resUohm);
        openUv = setUv = noLoadUv(p);
    }

    /* No load: the voltage without a drop, for the next start */
    PA_COLD_INL void rest()
    {
        filt   = 0;
        dropUv = 0u;
        setUv  = openUv;
    }

    /** na: mean of every current sample of the last dt us. Returns the set voltage, 0 <= it <= maxUv. */
    uint32_t step(const Pack &p, int64_t na, uint32_t dt, uint32_t maxUv)
    {
        rem += na * (int64_t)dt * p.speed;
        if (rem >= 1024) {
            const uint64_t u = (uint64_t)rem >> 10;
            rem &= 1023;
            used += u;
            left = left > u ? left - u : 0u;
        }
        const int32_t a = (int32_t)((dt << 15) / (dt + tau));   /* dt <= CFG_BATT_DT_MAX_US */
        filt += ((na * 256 - filt) * a) >> 15;
        const uint64_t i = filt > 0 ? (uint64_t)filt >> 8 : 0u;
        const uint64_t drop = mulHi(i * p.resUohm, 18446744074ull);   /* / 1e9: uV */
        openUv  = noLoadUv(p);
        dropUv  = drop > openUv ? openUv : (uint32_t)drop;
        maxDropUv = dropUv > maxDropUv ? dropUv : maxDropUv;
        setUv   = openUv - dropUv;
        setUv   = setUv > maxUv ? maxUv : setUv;
        lowUs   = setUv >= p.cutUv ? 0u : (lowUs < 0x7FFFFFFFu ? lowUs + dt : lowUs);
        return setUv;
    }

    bool empty() const { return left == 0u || lowUs >= CFG_BATT_CUT_US; }
};

}  // namespace BattLogic
