/*
 * board/OverRange.h - a range the user fixed, with more current than it reads. The three shunts are in series, so the
 * pins stay and the next coarser amplifier is read: LOW -> MID -> HIGH, and back when the current fits again. Pure
 * logic: RangeCmp hands it the current samples two at a time, test/overrange_test.cpp tests it.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct OverRange {
    struct Lim {
        uint16_t in, floor;   /* codes of the range read: the finer range reads what is under 'in' and over 'floor' */
    };

    uint8_t  base, read;      /* 0 LOW, 1 MID, 2 HIGH: the range the user fixed and the one read */
    uint8_t  low;
    uint16_t n, under;
    uint16_t need, fit;       /* blocks in a row that fit before the finer range is read, and so far */
    uint32_t since;           /* pairs since the last way down */
    uint32_t sum;

    void start(uint8_t b)
    {
        base = read = b;
        under = fit = 0u;
        need        = 1u;
        since       = CFG_OVER_SOON_N;
        fresh();
    }

    void fresh()
    {
        low = 0u;
        n   = 0u;
        sum = 0u;
    }

    /* Two new samples, 0 = not there. to[k]: the way from range k + 1 into k. true: 'read' is another range. */
    bool step(uint16_t a, uint16_t b, const Lim (&to)[2])
    {
        if (a == 0u || b == 0u) {
            return false;
        }
        since += since < CFG_OVER_SOON_N ? 1u : 0u;
        if (read < 2u) {
            low = a < CFG_OVER_FLOOR_CODE && b < CFG_OVER_FLOOR_CODE ? (uint8_t)(low + 1u) : 0u;
            if ((a >= CFG_ACQ_SAT_CODE && b >= CFG_ACQ_SAT_CODE) || low >= CFG_OVER_FLOOR_N) {
                read++;
                /* Back again at once: the current sits at the end of the finer range. Longer and longer in this one, or it
                 * went to and fro 60 times in 30 ms [V] 26.806 */
                need  = since >= CFG_OVER_SOON_N ? 1u : need > CFG_OVER_TRY_N / 4u ? (uint16_t)CFG_OVER_TRY_N : (uint16_t)(need * 4u);
                under = fit = 0u;
                fresh();
                return true;
            }
        }
        if (read == base) {
            return false;
        }
        const Lim &l = to[read - 1u];
        if (a >= l.in || b >= l.in) {
            n   = 0u;
            fit = 0u;
            sum = 0u;
            return false;
        }
        sum += (uint32_t)a + b;
        if (++n < CFG_OVER_BACK_N) {
            return false;
        }
        /* Under the floor: the current comes back, or this range's zero is off by that much. The finer one is tried now and then */
        const bool in = sum / (2u * CFG_OVER_BACK_N) > l.floor;
        fresh();
        fit   = in ? (uint16_t)(fit + 1u) : 0u;
        under = in ? 0u : (uint16_t)(under + 1u);
        if (fit < need && under < CFG_OVER_TRY_N) {
            return false;
        }
        under = fit = 0u;
        since       = 0u;
        read--;
        return true;
    }
};

/* How long a fixed LOW or MID carries this current before the unit goes to HIGH. 0 = for good. */
inline uint32_t overLeaveMs(uint32_t ma)
{
    return ma < CFG_OVER_LEAVE_MA ? 0u : ma < CFG_OVER_FAST_MA ? CFG_OVER_LEAVE_MS : CFG_OVER_FAST_MS;
}
