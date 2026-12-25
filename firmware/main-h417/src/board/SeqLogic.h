/*
 * board/SeqLogic.h - the sequence: which VSET code belongs to each tick. PORTABLE, host test test/seq_test.cpp.
 *
 * tick() runs in the VSET ramp interrupt every CFG_SEQ_TICK_US: no divide in it but at the start of a step.
 * STEP, HOLD: the voltage at once, held 'hold'. RAMP: a line from the voltage before to V in 'ramp', then held.
 * SIN, SQU: between the voltage before the step and V, one period in 'ramp', for 'hold'. They end where they are.
 * The output follows as it follows any setpoint: up at 0.7 V/ms at most, down at 21 mV/ms (16 under 3.4 V), slower on a DUT capacitor near the current limit.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

namespace SeqLogic {

enum Shape : uint8_t { Step, Ramp, Hold, Sin, Squ, kShapes };

struct Item {
    uint16_t code;            /* VSET for V */
    uint16_t iset;            /* ISET for the limit */
    uint32_t ramp : 29;       /* ticks; SIN, SQU: the period */
    uint32_t shape : 3;
    uint32_t hold : 29;       /* ticks */
    uint32_t : 3;
    uint32_t ua : 22;         /* the limit as asked */
    uint32_t mvLow : 10;      /* V as asked, 14 bits */
    uint32_t stopUa : 22;     /* 0 = none */
    uint32_t mvHigh : 4;
    uint32_t : 6;

    uint32_t mv() const { return mvLow | (uint32_t)mvHigh << 10; }
    void     setMv(uint32_t v)
    {
        mvLow  = v & 0x3FFu;
        mvHigh = (v >> 10) & 0xFu;
    }
};
static_assert(sizeof(Item) == 20u, "20 B a step");
static_assert(kShapes <= 8u && CFG_SEQ_MAX_TICKS < 1u << 29 && CFG_ISET_MAX_MA * 1000u < 1u << 22 && CFG_VOUT_MAX_MV < 1u << 14, "every value fits");

/* (1 - cos) / 2 over half a period, x 32768 */
constexpr uint16_t kWave[33] = {0, 79, 315, 705, 1247, 1935, 2761, 3719, 4799, 5990, 7282, 8661, 10114, 11628, 13188, 14778,
                                16384, 17990, 19580, 21140, 22654, 24107, 25486, 26778, 27969, 29049, 30007, 30833, 31521,
                                32063, 32453, 32689, 32768};

inline uint32_t wave(uint32_t phase)   /* phase: a period = 2^32. 0..32768 */
{
    const uint32_t half = phase < 0x80000000u ? phase : 0u - phase;   /* it is even */
    const uint32_t k = half >> 26, f = (half >> 10) & 0xFFFFu;
    return k >= 32u ? 32768u : kWave[k] + (((uint32_t)(kWave[k + 1u] - kWave[k]) * f) >> 16);
}

struct Run {
    const Item *st = nullptr;
    uint16_t n = 0u, idx = 0u;
    uint32_t reps = 1u, rep = 0u;
    uint32_t t = 0u, len = 0u;     /* tick in the step, its ticks */
    uint32_t sec = 0u, sub = 0u;   /* since the start */
    uint16_t from = 0u, now = 0u;
    uint32_t mag = 0u;             /* |code - from| */
    bool     down = false;
    uint32_t q = 0u, r = 0u, e = 0u;   /* codes per tick and its rest; SIN, SQU: phase per tick */
    uint32_t pos = 0u;

    static uint32_t ticks(const Item &s) { return s.shape == Ramp ? s.ramp + s.hold : s.hold; }

    void start(const Item *items, uint16_t count, uint32_t repeats, uint16_t code)
    {
        *this = Run{};
        st    = items;
        n     = count;
        reps  = repeats;
        now   = code;
        load();
    }

    void load()
    {
        const Item &s = st[idx];
        from = now;
        down = s.code < from;
        mag  = down ? (uint32_t)(from - s.code) : (uint32_t)(s.code - from);
        t    = 0u;
        len  = ticks(s);
        pos  = 0u;
        e    = 0u;
        q = r = 0u;
        if (s.shape == Ramp && s.ramp != 0u) {
            q = mag / s.ramp;
            r = mag - q * s.ramp;
        } else if (s.shape == Sin || s.shape == Squ) {
            q = 0xFFFFFFFFu / s.ramp;   /* 2^32 / period, and the rest */
            r = 0xFFFFFFFFu - q * s.ramp + 1u;
            if (r >= s.ramp) {
                r -= s.ramp;
                q++;
            }
        }
    }

    /** One tick. false = the end was reached (code stays). fresh: a step begins, its current limit is due. */
    bool tick(uint16_t &code, bool &fresh)
    {
        fresh = t == 0u;
        if (t != 0u && t >= len) {   /* the step is over: the next one begins on this tick. A step takes a tick at least */
            if (++idx >= n) {
                idx = 0u;
                if (++rep >= reps) {
                    idx = (uint16_t)(n - 1u);
                    rep = reps - 1u;
                    code = now;
                    return false;
                }
            }
            load();
            fresh = true;
        }
        const Item &s = st[idx];
        uint32_t    d = mag;
        if (s.shape == Ramp && t < s.ramp) {
            pos += q;
            e += r;
            if (e >= s.ramp) {
                e -= s.ramp;
                pos++;
            }
            d = pos;
        } else if (s.shape == Sin) {
            d = (mag * wave(pos)) >> 15;
        } else if (s.shape == Squ) {
            d = pos < 0x80000000u ? mag : 0u;
        }
        if (s.shape == Sin || s.shape == Squ) {
            pos += q;
            e += r;
            if (e >= s.ramp) {
                e -= s.ramp;
                pos++;
            }
        }
        now  = (uint16_t)(down ? from - d : from + d);
        code = now;
        t++;
        if (++sub >= 1000000u / CFG_SEQ_TICK_US) {
            sub = 0u;
            sec++;
        }
        return true;
    }
};

}  // namespace SeqLogic
