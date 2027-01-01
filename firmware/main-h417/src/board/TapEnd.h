/*
 * board/TapEnd.h - where a tap of the slow ADC is going, read while it is still on its way. SENSE_DIV and OUT_DIV are 7 x 47 k over 47 k with
 * 100 nF: 41 kOhm, 4.11 ms. Once the voltage in front stands still the tap is its end plus a part that dies away with that time, whatever
 * happened before: K1 closed, the output rose, the stream began to load the tap (1 %, run 26.74). Two unknowns, a straight line over
 * exp(-t / 4.11 ms): the end is where it meets 0. No hardware: test/sense_quick_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

/* exp(-16 us x 2^k / 4.11 ms), 1 = 2^15: a factor for every bit of the time */
static PA_COLD_DATA const uint16_t kTapBit[12] = {32641, 32514, 32262, 31763, 30789, 28930, 25541, 19909, 12096, 4465, 608, 11};

struct TapEnd {
    static constexpr uint8_t kMax = 8u;

    int16_t  code[kMax];
    uint32_t us[kMax];     /* the end of its conversion */
    uint32_t n = 0u;       /* readings since reset() */
    uint32_t from = 0u;    /* and only of conversions that began after this */

    int32_t end  = 0;      /* 1/16 code */
    int32_t miss = 0;      /* how far off it can be with the parts CFG_TAP_TOL_PCT off, 1/16 code */
    bool    fine = false;  /* the noise of the readings makes it less than 0.15 mV uncertain: 8 in a row, or 4 over two time constants */

    void reset(uint32_t at)
    {
        n    = 0u;
        from = at + CFG_TAP_CONV_US;
    }
    void add(int16_t c, uint32_t at)
    {
        if ((int32_t)(at - from) < 0) {
            return;   /* asked for before the reset, taken after it: with a long main loop pass 5 ms old */
        }
        code[n % kMax] = c;
        us[n % kMax]   = at;
        n++;
    }
    /* exp(-dt / 4.11 ms), 1 = 2^15 */
    PA_COLD_OWN("tap") static int32_t part(uint32_t dt)
    {
        uint32_t x = 32768u, k = dt >> 4;
        if (k >= 4096u) {
            return 0;
        }
        for (uint8_t b = 0u; k != 0u; b++, k >>= 1) {
            x = (k & 1u) != 0u ? (x * kTapBit[b] + 16384u) >> 15 : x;
        }
        return (int32_t)x;
    }
    /* false: too few readings, or too close together */
    PA_COLD_OWN("tap") bool solve()
    {
        const int32_t m = n < kMax ? (int32_t)n : (int32_t)kMax;
        if (m < CFG_TAP_MIN_N) {
            return false;
        }
        const uint32_t old  = n - (uint32_t)m;
        const int32_t  base = code[(n - 1u) % kMax];
        int64_t        sxy = 0;
        int32_t        sxx = 0, sxg = 0, sx = 0, sy = 0, sg = 0;
        for (uint32_t k = old; k != n; k++) {
            const uint32_t t = us[k % kMax] - us[old % kMax];
            const int32_t  x = part(t) >> 3, y = code[k % kMax] - base;   /* x: 1 = 2^12, the sums fit */
            const int32_t  g = x == 0 ? 0 : (int32_t)(t * (uint32_t)x / 4110u);   /* what a wrong time does to x */
            sx += x;
            sy += y;
            sg += g;
            sxx += x * x;
            sxg += x * g;
            sxy += (int64_t)x * y;
        }
        const int32_t dx = sxx * m - sx * sx;
        if (dx < m * m << 18) {   /* they cover less than half a time constant */
            return false;
        }
        const int32_t a = (int32_t)(((sxy * m - (int64_t)sx * sy) << 16) / dx);   /* the dying part at the first of them, 1/16 code */
        end  = base * 16 + (sy * 16 - (int32_t)(((int64_t)a * sx) >> 12)) / m;
        fine = sxx * 2 <= dx;
        const int32_t e = (int32_t)(((int64_t)sg * sxx - (int64_t)sx * sxg) / dx);   /* how far the end moves with it, 1 = 2^12 a whole time constant */
        const int64_t w = (int64_t)a * e * CFG_TAP_TOL_PCT / 100;
        miss = (int32_t)((w < 0 ? -w : w) >> 12) + (fine ? 0 : 32);
        return true;
    }
};
