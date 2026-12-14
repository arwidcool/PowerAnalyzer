/*
 * board/ProtectLogic.h - pure logic for the F21 short guard and the supply-drop fault. No hardware, no clock:
 * the caller passes the time. Header only, so the host test builds it with a plain C++ compiler.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "fixmath.h"

namespace ProtectLogic {

/** CC law, inverse (CURRENT-SPEC 2): applied ISET code to the limit in mA, uncalibrated. */
inline uint32_t maForIsetCode(uint32_t code)
{
    const uint32_t isetUv = (uint32_t)(((uint64_t)code * CFG_VREF_UV) >> CFG_ISET_DAC_BITS);   /* a shift, no division */
    const uint32_t ccUv   = Fix::mulDiv<CFG_ISET_DIV_PPM, 1000000u, CFG_VREF_UV>(isetUv);
    return ccUv > CFG_CC_ZERO_UV ? (ccUv - CFG_CC_ZERO_UV) / CFG_CC_UV_PER_MA : 0u;
}

/** F21: over the limit by the margin for CFG_ILIM_TRIP_MS in a row. */
struct FoldTrip {
    bool     over;
    uint32_t firstUs, lastUs;
    bool     hold;
    uint32_t holdUntilUs;
    bool     haveRef;
    uint32_t refMa;

    void reset() { over = false; hold = false; haveRef = false; }

    /** One current reading. True when the guard trips. */
    bool sample(uint32_t nowUs, uint32_t ma, uint32_t limitMa)
    {
        if (haveRef && limitMa + CFG_ILIM_HOLDOFF_STEP_MA < refMa) {   /* limit lowered: let the loop catch up */
            hold        = true;
            holdUntilUs = nowUs + CFG_ILIM_HOLDOFF_US;
            refMa       = limitMa;
            over        = false;
        } else if (!haveRef || limitMa > refMa) {
            refMa   = limitMa;
            haveRef = true;
        }
        if (hold && (int32_t)(nowUs - holdUntilUs) < 0) {
            over = false;
            return false;
        }
        hold = false;
        if (ma <= limitMa + CFG_ILIM_TRIP_MARGIN_MA) {
            over = false;
            return false;
        }
        if (over && (uint32_t)(nowUs - lastUs) > CFG_ILIM_MAX_GAP_US) {
            over = false;
        }
        if (!over) {
            over    = true;
            firstUs = nowUs;
        }
        lastUs = nowUs;
        return (uint32_t)(nowUs - firstUs) >= CFG_ILIM_TRIP_MS * 1000u;
    }
};

/** Input voltage under CFG_SUPPLY_LOW_MV is low; it stays low until LOW + HYST. */
struct SupplyLow {
    bool low;
    bool update(uint32_t mv)
    {
        if (!low && mv < CFG_SUPPLY_LOW_MV) {
            low = true;
        } else if (low && mv >= CFG_SUPPLY_LOW_MV + CFG_SUPPLY_HYST_MV) {
            low = false;
        }
        return low;
    }
};

/** A condition held for minMs in a row. */
struct HeldFor {
    bool     run;
    uint32_t sinceMs;
    bool     update(uint32_t nowMs, bool cond, uint32_t minMs)
    {
        if (!cond) {
            run = false;
            return false;
        }
        if (!run) {
            run     = true;
            sinceMs = nowMs;
        }
        return (uint32_t)(nowMs - sinceMs) >= minMs;
    }
};

}  // namespace ProtectLogic
