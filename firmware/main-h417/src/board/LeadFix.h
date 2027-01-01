/*
 * board/LeadFix.h - remote sense: the drop of the wires follows the load (owner 12-29). Resistance = drop / current while the
 * current is steady; the main loop then adds resistance x current to the output. The current is the mean of every sample over
 * CFG_LEAD_MS, so spikes do not move the output, and it moves only once two of them agree: following a change while it goes on swings
 * with a big capacitor at the device. The slow ADC trims what is left (Sense). No hardware: test/leadfix_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

/* A slow mean far off, taken while the current moved, counts only when the one before says the same: the surge of a device being switched on pulled one mean
 * down, and the output went 56 mV up on it [V] 12-29 */
struct Agree {
    int32_t last = 0;
    bool ok(int32_t v)
    {
        const int32_t d = v - last, a = (v < 0 ? -v : v) / 4;
        last = v;
        return d <= a && d >= -a;
    }
};

struct LeadFix {
    int32_t r = 0;             /* resistance, 2^-30 x 1e9 ohm: uV = r x i >> 20, i in 1024 nA. 0 = not known */
    int32_t now = 0;           /* drop at the last mean current, uV */
    int32_t out = 0;           /* what the output should have on top of the rest, uV */
    int32_t set = 0;           /* what it has */
    int32_t i = 0, sum = 0;    /* 1024 nA */
    int32_t lo = 0, hi = 0;    /* span of i since the last slow mean */
    uint8_t n = 0;
    int32_t iLook = 0;         /* the current at the last slow mean */
    bool    same = false;      /* and it is the same now: the rest is of this load */
    bool    still = false;     /* no load step in that mean, its last ms too. A quarter: a big capacitor behind the wires is slow */
    int32_t ref = 0, last = 0; /* the current at the last quick correction; the mean before this one */
    bool    span = false, fresh = false, up = false, steady = false;   /* steady: the current stood still behind the last slow mean */

    /* every ms */
    void feed(int32_t ik)
    {
        sum += ik;
        if (++n >= CFG_LEAD_MS) {
            mean();
        }
    }
    PA_COLD_OWN("lead") void mean()
    {
        last  = i;
        i     = sum / n;
        sum   = 0;
        n     = 0u;
        lo    = !span || i < lo ? i : lo;
        hi    = !span || i > hi ? i : hi;
        span  = true;
        const int32_t was = now;
        now   = at(i);
        const int32_t c = now > was ? now - was : was - now, d = now > out ? now - out : out - now;
        out   = c <= d / CFG_LEAD_STILL_DIV ? now : out;
        fresh = true;
    }
    /* The resistance is not known, and the load has stepped and stands still again: read the leads now */
    PA_COLD_OWN("lead") bool stepped()
    {
        const int32_t d = i > ref ? i - ref : ref - i, c = i > last ? i - last : last - i;
        if (r != 0 || d < CFG_LEAD_MIN_UA || c > d / CFG_LEAD_STILL_DIV) {
            return false;
        }
        ref = i;
        return true;
    }
    int32_t at(int32_t ik) const { return (int32_t)(((int64_t)r * ik) >> 20); }

    /* Once per slow mean, first */
    PA_COLD_OWN("lead") void look()
    {
        const bool    was = still;
        const int32_t p   = n != 0u ? sum / n : i, a = p < lo ? p : lo, b = p > hi ? p : hi;   /* p: since the last 10 ms */
        steady = span && b - a <= b / 32 + 100;   /* the last ms too: a load step in them is in the slow mean, and not in lo and hi */
        still  = span && b - a <= b / 4 + 100;
        span   = false;
        const int32_t d = i - iLook;
        same   = was && still && steady && d <= i / 32 + 100 && d >= -(i / 32 + 100);   /* the rest is from the mean before. With 1 A in it and 0.1 A now the
                                                                               * wires were learned 10 times too long, OUT+ went 0.9 V over */
        iLook  = i;
    }
    /* Once per slow mean. rest: drop less now, uV. Returns what moved from the rest into now. The output stays where it is */
    PA_COLD_OWN("lead") int32_t learn(int32_t rest)
    {
        const int32_t drop = rest + now;
        if (!same || i < CFG_LEAD_MIN_UA || drop < CFG_LEAD_MIN_UV) {
            return 0;
        }
        const int64_t q  = ((int64_t)drop << 20) / i;
        const int32_t to = q > CFG_LEAD_MAX_R ? CFG_LEAD_MAX_R : (int32_t)q;
        const int32_t d  = to - r;
        if (r != 0 && d <= r / 32 && d >= -(r / 32)) {
            return 0;
        }
        r = to;
        const int32_t was = now;
        now  = at(i);
        out += now - was;
        set += now - was;
        return now - was;
    }
    /* DAC codes to move now: whole ones, and one and a half to turn back: with 47 mF behind 1.5 ohm a single one went to and fro */
    int32_t codes(int32_t codeUv)
    {
        fresh = false;
        const int32_t d = out - set, c = d / codeUv;
        if (c == 0 || ((c > 0) != up && d * 2 < codeUv * 3 && d * 2 > -codeUv * 3)) {
            return 0;
        }
        up = c > 0;
        return c;
    }
};
