/*
 * board/ProtectLogic.h - pure logic for the F21 short guard, the supply-drop fault, the setpoint ramp and shaping,
 * the OVP envelope and the self-test limit. No hardware, no clock:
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

/** F21: over the limit by the margin for CFG_ILIM_TRIP_SLOW_US in a row, or by CFG_ILIM_FAST_MA for CFG_ILIM_TRIP_MS. */
struct FoldTrip {
    bool     over, fast;
    uint32_t firstUs, fastUs, lastUs;
    bool     hold;
    uint32_t holdUntilUs;
    bool     haveRef;
    uint32_t refMa;

    void reset() { over = false; fast = false; hold = false; haveRef = false; }

    /** One current reading. True when the guard trips. */
    bool sample(uint32_t nowUs, uint32_t ma, uint32_t limitMa)
    {
        if (haveRef && limitMa + CFG_ILIM_HOLDOFF_STEP_MA < refMa) {   /* limit lowered: let the loop catch up */
            hold        = true;
            holdUntilUs = nowUs + CFG_ILIM_HOLDOFF_US;
            refMa       = limitMa;
            over        = false;
            fast        = false;
        } else if (!haveRef || limitMa > refMa) {
            refMa   = limitMa;
            haveRef = true;
        }
        if (hold && (int32_t)(nowUs - holdUntilUs) < 0) {
            over = false;
            fast = false;
            return false;
        }
        hold = false;
        if (ma <= limitMa + CFG_ILIM_TRIP_MARGIN_MA) {
            over = false;
            fast = false;
            return false;
        }
        if (over && (uint32_t)(nowUs - lastUs) > CFG_ILIM_MAX_GAP_US) {
            over = false;
            fast = false;
        }
        if (!over) {
            over    = true;
            firstUs = nowUs;
        }
        lastUs = nowUs;
        if (ma <= limitMa + CFG_ILIM_FAST_MA) {
            fast = false;
        } else if (!fast) {
            fast   = true;
            fastUs = nowUs;
        }
        return (uint32_t)(nowUs - firstUs) >= CFG_ILIM_TRIP_SLOW_US ||
               (fast && (uint32_t)(nowUs - fastUs) >= CFG_ILIM_TRIP_MS * 1000u);
    }
};

/** S11: ramp rate that fits the DUT capacitor. rateQ12 scales the ramp step, 4096 = full rate. */
struct RampRate {
    uint32_t rateQ12 = CFG_RAMP_START_Q12;

    /** One current reading while the setpoint rises. True: near the limit, hold the setpoint close to OUT+. */
    bool sample(uint32_t ma, uint32_t limitMa)
    {
        if (ma > limitMa) {
            rateQ12 -= rateQ12 / 4u;
            rateQ12 = rateQ12 < CFG_RAMP_MIN_Q12 ? CFG_RAMP_MIN_Q12 : rateQ12;
        } else {
            rateQ12 += rateQ12 / (ma < limitMa / 2u ? CFG_RAMP_GROW_LOW : CFG_RAMP_GROW_HIGH) + 1u;
            rateQ12 = rateQ12 > 4096u ? 4096u : rateQ12;
        }
        return ma >= limitMa * CFG_VSET_RAMP_LIMIT_PCT / 100u;
    }
    void stop() { rateQ12 = rateQ12 > CFG_RAMP_START_Q12 ? CFG_RAMP_START_Q12 : rateQ12; }   /* the next ramp starts slow */
    uint32_t step(uint32_t full) const
    {
        const uint32_t s = (full * rateQ12) >> 12;
        return s == 0u ? 1u : s;
    }
};

/** S11: OUT+ still reaching new highs after a raised setpoint: the current charges a capacitor, it is not a short.
 *  Only a new high counts: current ripple in a short moves OUT+ up and down, but cannot keep raising its highest. */
struct ChargeWatch {
    bool     on    = false;
    uint32_t refMv = 0u;
    uint32_t gainUs = 0u;

    void start(uint32_t nowUs, uint32_t outMv) { on = true; refMv = outMv; gainUs = nowUs; }
    /** done: OUT+ is at the target, the watch ends. False while OUT+ makes no new high. */
    bool update(uint32_t nowUs, uint32_t outMv, bool done)
    {
        if (!on) {
            return false;
        }
        if (outMv >= refMv + CFG_RAMP_GAIN_MV) {
            refMv  = outMv;
            gainUs = nowUs;
        }
        if (done) {
            on = false;
            return false;
        }
        return (uint32_t)(nowUs - gainUs) <= CFG_RAMP_GAIN_US;
    }
};

/** S10.7: DAC code for a setpoint code, one call per ramp tick, dtUs since the last one. yQ8 follows the pole of the
 *  OUT+ divider from the codes really sent, so a code clipped at 0 or full scale does not upset it. */
template <uint32_t GAIN_Q8, uint32_t TAU_US, bool BOTH = false>
struct LeadStage {
    uint32_t yQ8   = 0u;
    uint16_t xPrev = 0u;
    uint16_t sent  = 0u;

    void reset(uint16_t x) { yQ8 = (uint32_t)x << 8; xPrev = x; sent = x; }
    bool settled(uint16_t x) const { return sent == x && yQ8 == (uint32_t)x << 8; }

    /** on: shape a rising setpoint. */
    uint16_t update(uint16_t x, bool on, uint32_t dtUs)
    {
        const uint32_t dt = dtUs > 250u ? 250u : dtUs;   /* keeps the product in 32 bits */
        const uint32_t sq = (uint32_t)sent << 8;
        const uint32_t e  = sq > yQ8 ? sq - yQ8 : yQ8 - sq;
        const uint32_t s  = e * dt / TAU_US;
        yQ8               = s == 0u ? sq : (sq > yQ8 ? yQ8 + s : yQ8 - s);
        if (!on && x > xPrev) {
            yQ8 += (uint32_t)(x - xPrev) << 8;    /* LOW range: no new boost, one already out still fades */
        }
        xPrev             = x;
        const uint32_t xq = (uint32_t)x << 8;
        sent              = x;
        if (xq > yQ8) {
            const uint32_t code = x + ((((xq - yQ8) >> 4) * GAIN_Q8) >> 12);
            sent                = (uint16_t)(code > 65535u ? 65535u : code);
        }
        if constexpr (BOTH) {                 /* second stage: goes under x as the first one's boost fades */
            if (xq < yQ8 && on) {
                const uint32_t cut = (((yQ8 - xq) >> 4) * GAIN_Q8) >> 12;
                sent               = (uint16_t)(cut > x ? 0u : x - cut);
            }
        }
        return sent;
    }
};

/** The shaping of the fitted board. HW-26 adds a second slow pole, so it gets two stages, in every range. */
#if CFG_HW_NOISE_FIX
struct VsetShape {
    LeadStage<CFG_VSET_LEAD1_GAIN_Q8, CFG_VSET_LEAD1_TAU_US> a;
    LeadStage<CFG_VSET_LEAD2_GAIN_Q8, CFG_VSET_LEAD2_TAU_US, true> b;
    uint16_t last = 0u;
    bool     up   = false;   /* the setpoint went up last: shape. A fall goes out as it is */

    void reset(uint16_t x) { a.reset(x); b.reset(x); last = x; up = false; }
    bool settled(uint16_t x) const { return a.settled(x) && b.settled(x); }
    uint16_t update(uint16_t x, bool, uint32_t dtUs)
    {
        up   = x == last ? up : x > last;
        last = x;
        if (!up) {
            reset(x);
            return x;
        }
        return b.update(a.update(x, true, dtUs), true, dtUs);
    }
};
#else
using VsetShape = LeadStage<CFG_VSET_SHAPE_GAIN_Q8, CFG_VSET_SHAPE_TAU_US>;
#endif

/** OVP envelope in mV. hold: the DUT side may be keeping OUT+ up, so the envelope stops at the measured OUT+.
 *  It never goes up with the output: a rise over the margin still trips. */
inline uint32_t ovpEnvelope(uint32_t env, uint32_t dtMs, uint32_t sentMv, uint32_t outMv, bool hold)
{
    const uint32_t fall = dtMs * CFG_OVP_FALL_MV_PER_MS;
    uint32_t       e    = env > fall ? env - fall : 0u;
    if (hold) {
        const uint32_t keep = env < outMv ? env : outMv;
        e = e < keep ? keep : e;
    }
    return e < sentMv ? sentMv : e;
}

/** Self-test limit in uV at the dividers. A dead buffer reads 0, so the difference is all of SENSE+: always over. */
inline uint32_t selfTestLimitUv(uint32_t senseUv, uint32_t tolUv, bool k1Open)
{
    uint32_t lim = tolUv > CFG_SELFTEST_FLOOR_UV ? tolUv : CFG_SELFTEST_FLOOR_UV;
    if (k1Open) {
        const uint32_t q = senseUv / 4u;
        const uint32_t p = q < CFG_SELFTEST_POSTS_UV ? q : CFG_SELFTEST_POSTS_UV;
        lim = p > lim ? p : lim;
    }
    return lim;
}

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

/** Running mean of readings that come at any pace. Time constant 2^shift us. */
template <uint8_t SHIFT>
struct Mean {
    int64_t q16 = 0;
    bool    have = false;

    void add(int32_t ua, uint32_t dtUs)
    {
        const int64_t x = (int64_t)ua * 65536;
        q16  = !have || (dtUs >> SHIFT) != 0u ? x : q16 + (((x - q16) * (int64_t)dtUs) >> SHIFT);
        have = true;
    }
    uint32_t ua() const { return q16 > 0 ? (uint32_t)(q16 >> 16) : 0u; }
};

/** F22: current limit that keeps the LDO at maxMw. Off until the mean power is over it, then maxMw / drop, until the set
 *  limit fits again or the power is under half. */
struct PowerLimit {
    static constexpr uint32_t kNone = 0xFFFFFFFFu;
    Mean<CFG_LDO_P_AVG_SHIFT> mw, drop;
    uint32_t capMa = kNone;

    PowerLimit() { reset(); }
    static uint32_t dropMv(uint32_t ldoMv)
    {
        return ldoMv + CFG_LDO_DROP_MIN_MV >= CFG_VPRE_FLOOR_MV ? CFG_LDO_DROP_MIN_MV : CFG_VPRE_FLOOR_MV - ldoMv;
    }
    void reset()
    {
        mw.q16 = 0;
        mw.have = true;      /* starts from no heat, not from the first reading */
        drop.have = false;
        capMa = kNone;
    }
    /** One reading. The limit in mA that holds the power, kNone: not needed. */
    uint32_t sample(uint32_t dtUs, uint32_t ma, uint32_t ldoMv, uint32_t setMa, uint32_t maxMw)
    {
        const uint32_t dt = dtUs > CFG_LDO_P_DT_MAX_US ? CFG_LDO_P_DT_MAX_US : dtUs;
        const uint32_t d  = dropMv(ldoMv);
        mw.add((int32_t)(d * ma / 1000u), dt);
        drop.add((int32_t)d, dt);
        if (capMa == kNone ? mw.ua() <= maxMw : mw.ua() < maxMw / 2u) {
            capMa = kNone;
            return capMa;
        }
        const uint32_t cap = maxMw * 1000u / drop.ua();
        if (cap >= setMa) {
            capMa = kNone;
        } else if (capMa == kNone || (cap > capMa ? cap - capMa : capMa - cap) >= CFG_LDO_P_STEP_MA) {
            capMa = cap;
        }
        return capMa;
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
