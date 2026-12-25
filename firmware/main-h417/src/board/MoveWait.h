/*
 * board/MoveWait.h - when a setpoint move that starts in LOW takes MID. Pure logic, test/movewait_test.cpp.
 *
 * LOW's 200 R carries the load and the board's own draw, 60 to 120 uA raw over 3 V. Its drop goes into the 47 uF when the
 * bypass closes: 76 mA per mA in the 2 R, then the LDO stands off for 0.1 ms and comes back with up to 6 mA [V] 288 changes.
 * With 15 to 20 uA in LOW the same change makes 0.6 mA and no second spike. So the change waits until OUT+ goes down fast
 * enough for the 47 uF to carry that draw:
 *   fall  the ramp starts in LOW, MID comes when LOW reads under CFG_MOVE_LOW_NA. LOW reads all of it: no time is lost
 *   rise  the setpoint goes down first (Dip), about 1 ms, then MID, then the ramp from where the setpoint was
 * Nothing here touches a reading. A load over LOW's limit takes MID at once, as always.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct MoveWait {
    enum class Go : uint8_t { Stay, Mid, Over };

    volatile bool on = false;
    bool          up = false;

    void start(bool rise)
    {
        up = rise;
        on = true;
    }
    /* Two new LOW samples, 0 = none yet. ramp: the setpoint moves, or moved less than the tail ago. Over: the fall ended and
     * LOW could read all of it. */
    Go sample(uint16_t a, uint16_t b, uint16_t code, bool ramp) const
    {
        if (!on || a == 0u || b == 0u) {
            return Go::Stay;
        }
        if (a < code && b < code) {
            return Go::Mid;
        }
        return up || ramp ? Go::Stay : Go::Over;
    }
};

/* The setpoint's way down before a rise, one step per ramp tick. */
struct Dip {
    bool     on = false;
    uint16_t from = 0u, n = 0u;

    void start(uint16_t want)
    {
        on   = true;
        from = want;
        n    = 0u;
    }
    /* waits: the range is still LOW. true = down to want, false = over, want is back where the rise starts */
    bool step(uint16_t &want, bool waits)
    {
        if (waits && n < CFG_DIP_TICKS_MAX) {
            n++;
            want = want > CFG_DIP_STEP + 1u ? (uint16_t)(want - CFG_DIP_STEP) : 1u;
            return true;
        }
        on   = false;
        want = from;
        return false;
    }
};
