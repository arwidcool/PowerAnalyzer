/*
 * board/OverRange.h - a range the user fixed, with more current than it reads. The three shunts are in series, so the
 * pins stay and the next coarser amplifier is read: LOW -> MID -> HIGH, and back when the current fits again. The same for current
 * that comes back under the lower end, as from the capacitor on OUT+ after a switch-off (owner 12-27: always the right range, up or
 * down, fast). Pure logic: RangeCmp hands it the current samples two at a time, test/overrange_test.cpp tests it.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct OverRange {
    struct Lim {
        uint16_t in;      /* code of the range read: the finer range reads what is under it ... */
        uint16_t floor;   /* ... and over this */
    };

    uint8_t  base, read;      /* 0 LOW, 1 MID, 2 HIGH: the range the user fixed and the one read */
    uint16_t n;
    uint16_t need, fit;       /* blocks in a row that fit before the finer range is read, and so far */
    uint32_t since;           /* pairs since the last way down */
    uint32_t sum;             /* back: the mean of a block decides, one sample of HIGH is too noisy for MID's lower end */
    uint8_t  low;             /* pairs in a row at the lower end */
    bool     back;            /* it went up for current that comes back */

    void start(uint8_t b)
    {
        base = read = b;
        n = fit = 0u;
        need    = 1u;
        since   = CFG_OVER_SOON_N;
        sum     = 0u;
        low     = 0u;
        back    = false;
    }

    /* Two new samples, 0 = not there. to[k]: the way from range k + 1 into k. end[k]: the lower end of range k. true: 'read' is another range. */
    bool step(uint16_t a, uint16_t b, const Lim (&to)[2], const uint16_t (&end)[2])
    {
        if (a == 0u || b == 0u) {
            return false;
        }
        since += since < CFG_OVER_SOON_N ? 1u : 0u;
        low = read < 2u && a < end[read] && b < end[read] ? (uint8_t)(low + 1u) : (uint8_t)0u;
        const bool under = low >= CFG_UNDER_HALVES;
        if (under || (read < 2u && a >= CFG_ACQ_SAT_CODE && b >= CFG_ACQ_SAT_CODE)) {
            back = under;
            low  = 0u;
            sum  = 0u;
            read++;
            /* Back again at once: the current sits at the end of the finer range. Over it: longer and longer in this one, or it
             * went to and fro 60 times in 30 ms [V] 26.806. Under its lower end the mean of 4 ms decides, as in Auto: growing there kept a
             * fixed LOW in MID for up to 0.75 s after a fall that LOW could read [V] 12-28 */
            need  = since >= CFG_OVER_SOON_N ? 1u : under ? (uint16_t)CFG_OVER_BACK_LONG : need > CFG_OVER_TRY_N / 4u ? (uint16_t)CFG_OVER_TRY_N : (uint16_t)(need * 4u);
            n = fit = 0u;
            return true;
        }
        if (read == base) {
            return false;
        }
        const Lim &l = to[read - 1u];
        sum += (uint32_t)a + b;
        if (!back && (a >= l.in || b >= l.in)) {
            n   = 0u;
            sum = 0u;
            fit = 0u;
            return false;
        }
        const uint32_t all = back ? (uint32_t)need * CFG_OVER_BACK_N : CFG_OVER_BACK_N;   /* back: one mean over all of it */
        if (++n < all) {
            return false;
        }
        n = 0u;
        const uint32_t s = sum;
        sum = 0u;
        if (back && (s <= (uint32_t)l.floor * 2u * all || s >= (uint32_t)l.in * 2u * all)) {
            return false;
        }
        if (!back && ++fit < need) {
            return false;
        }
        fit   = 0u;
        since = 0u;
        read--;
        return true;
    }
};

/* How long a fixed LOW or MID carries this current before the unit goes to HIGH. 0 = for good. */
inline uint32_t overLeaveMs(uint32_t ma)
{
    return ma < CFG_OVER_LEAVE_MA ? 0u : ma < CFG_OVER_FAST_MA ? CFG_OVER_LEAVE_MS : CFG_OVER_FAST_MS;
}
