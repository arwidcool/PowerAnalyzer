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

/** The capacitor on the posts, from the ramp itself: current over the speed of OUT+, both through the same mean, so the loop's lag
 *  drops out. capQ12 is the rate that needs CFG_RAMP_CHARGE_PCT of the limit. A load that draws a constant current looks like a
 *  huge capacitor: never under CFG_RAMP_CAP_MIN_Q12, 12 V in 0.14 s. */
struct RampFit {
    static constexpr uint32_t kN = 8u;   /* readings the speed is taken over: 2 ms */
    uint32_t mvQ4 = 0u, maQ4 = 0u, n = 0u;
    uint32_t was[kN] = {};
    uint32_t capQ12 = 4096u;

    /** mA the board's own 47 uF takes at a rate */
    static uint32_t own(uint32_t rateQ12) { return CFG_OUT_CAP_UF * (CFG_VSET_RAMP_UV_PER_MS / 1000u) * rateQ12 / 4096000u; }
    void stop() { n = 0u; capQ12 = 4096u; }
    void sample(uint32_t ma, uint32_t limitMa, uint32_t mv)
    {
        mvQ4 = n == 0u ? mv << 4 : mvQ4 + 2u * mv - (mvQ4 >> 3);
        maQ4 = n == 0u ? ma << 4 : maQ4 + 2u * ma - (maQ4 >> 3);
        const uint32_t old = was[n % kN];
        was[n % kN] = mvQ4;
        n++;
        if (n <= kN + 2u || mvQ4 < old + CFG_RAMP_FIT_MIN_MV * 16u) {
            return;   /* too slow to tell */
        }
        const uint32_t speed = (mvQ4 - old) * 4096u / (CFG_VSET_RAMP_UV_PER_MS / 1000u * 32u);   /* a rate: kN readings are 2 ms */
        const uint32_t ma1   = maQ4 / 16u;
        if (ma1 < 5u * own(speed) / 2u + CFG_RAMP_LOAD_MIN_MA) {
            capQ12 = 4096u;   /* nothing to speak of on the posts */
            return;
        }
        const uint32_t cap = speed * (limitMa * CFG_RAMP_CHARGE_PCT / 100u) / ma1;
        const uint32_t c   = cap > 4096u ? 4096u : cap < CFG_RAMP_CAP_MIN_Q12 ? CFG_RAMP_CAP_MIN_Q12 : cap;
        capQ12 = c < capQ12 ? c : capQ12 + ((c - capQ12) >> 3);
    }
};

/** S11: ramp rate that fits the DUT capacitor. rateQ12 scales the ramp step, 4096 = full rate.
 *  With something on the posts the setpoint rises at one even speed: at an even speed OUT+ stays an even way behind, and the
 *  charging current is flat. Braking by how far it was ahead, late and on a noisy OUT+, made that current swing: 105, 75, 100 mA
 *  into 1000 uF [V] 26.872. Being far ahead brakes only near CFG_RAMP_LEAD_CAP_MV. */
struct RampRate {
    uint32_t baseMa  = 0u;     /* drawn before the rise: a load, a capacitor at rest draws nothing. From off 0. Telling them apart in the
                                * rise itself failed: 2 of 8 charges of 1000 uF ran to 0.44 A [V] 26.901 */
    RampFit  fit;
    uint32_t rateQ12 = CFG_RAMP_START_Q12;
    bool     seen    = false;   /* something charges, for the rest of this rise */
    bool     even    = false;   /* the even speed has the ramp */
    uint32_t evenQ8  = 0u;      /* ... rateQ12 x 256 */
    uint32_t topQ12  = 0u, feelN = 0u, lastQ4 = 0u;   /* small limit: fastest even speed, readings in it, current x 16 a while ago */
    bool     mass = false, stepped = false;           /* the current went up with the speed: a capacitor; the last look went faster */
    int32_t  ownQ8   = 0;       /* mA x 256 of the board's own 47 uF, as late as the output follows */
    uint32_t refMv   = 0u, still = 0u;   /* OUT+ at its last gain, readings since: a short does not rise, nothing to wait for */

    /** One current reading while the setpoint rises. True: near the limit, hold the setpoint close to OUT+.
     *  aheadMv: the setpoint over OUT+. With only the board's own 47 uF the ramp stays as it was, tick for tick. */
    bool sample(uint32_t maAll, uint32_t limitAll, uint32_t mv, uint32_t aheadMv)
    {
        baseMa = fit.n == 0u || maAll < baseMa ? maAll : baseMa;
        /* Off current and limit alike. A load near the limit: as before, all of it counts */
        const uint32_t base    = baseMa * 100u < limitAll * CFG_VSET_RAMP_LIMIT_PCT ? baseMa : 0u;
        const uint32_t ma      = maAll - base;
        const uint32_t limitMa = limitAll - base;
        fit.sample(ma, limitMa, mv);
        const uint32_t soft  = (limitMa < CFG_RAMP_SOFT_MIN_MA ? CFG_RAMP_SOFT_MIN_MA : limitMa) * CFG_RAMP_SOFT_X;
        const bool     small = soft < CFG_RAMP_START_Q12;
        if (small && fit.n == 1u && rateQ12 > soft) {
            rateQ12 = soft;
        }
        const bool gain = mv >= refMv + CFG_RAMP_RISE_MV;   /* new highs only: a short wobbles */
        still = gain ? 0u : still + 1u;
        refMv = gain ? mv : refMv;
        ownQ8 += ((int32_t)(RampFit::own(rateQ12 * 16u) << 4) - ownQ8) >> CFG_RAMP_OWN_SHIFT;
        seen = seen || ma * 256u > 2u * (uint32_t)ownQ8 + (CFG_RAMP_SEEN_MA + (base / 16u < CFG_RAMP_SEEN_SWAY_MA ? base / 16u : CFG_RAMP_SEEN_SWAY_MA)) * 256u;
        const bool near = ma >= limitMa * CFG_VSET_RAMP_LIMIT_PCT / 100u;
        if (seen && still < CFG_RAMP_STILL_N) {
            if (!even && small) {
                rateQ12 = rateQ12 > soft ? soft : rateQ12;
                topQ12  = soft;
                feelN = lastQ4 = 0u;
                mass = stepped = false;
            }
            /* Slow for a capacitor only. A little faster: the current of a capacitor goes along, that of a motor or a current sink
             * does not, and those took over 0.7 s to 12 V at 20 mA */
            if (small && ++feelN % CFG_RAMP_FEEL_N == 0u) {
                const bool more = fit.maQ4 * 8u >= lastQ4 * 9u;
                mass    = mass || (stepped && more);
                stepped = !mass && !more && ma * 8u <= limitMa * 7u;
                topQ12 += stepped ? topQ12 / 4u : 0u;
                lastQ4  = fit.maQ4;
            }
            evenQ8 = even ? evenQ8 : rateQ12 << 8;
            even   = true;
            constexpr uint32_t kFrom = CFG_RAMP_LEAD_CAP_MV * CFG_RAMP_EASE_PCT / 100u;
            uint32_t goal = fit.capQ12 < CFG_RAMP_EVEN_Q12 ? fit.capQ12 : CFG_RAMP_EVEN_Q12;
            goal = small && goal > topQ12 ? topQ12 : goal;
            goal = aheadMv >= CFG_RAMP_LEAD_CAP_MV ? CFG_RAMP_MIN_Q12 :
                   aheadMv > kFrom ? goal * (CFG_RAMP_LEAD_CAP_MV - aheadMv) / (CFG_RAMP_LEAD_CAP_MV - kFrom) : goal;
            if (ma > limitMa) {
                evenQ8 -= evenQ8 / CFG_RAMP_EVEN_CUT;   /* the hardware holds the limit: by a quarter it swung 75 to 105 mA at 0.1 A [V] 26.872 */
            } else {
                const int32_t d = ((int32_t)(goal << 8) - (int32_t)evenQ8) >> CFG_RAMP_EVEN_SHIFT;
                evenQ8 = (uint32_t)((int32_t)evenQ8 + (d > (int32_t)(CFG_RAMP_EVEN_STEP << 8) ? (int32_t)(CFG_RAMP_EVEN_STEP << 8) : d));
            }
            rateQ12 = evenQ8 >> 8 < CFG_RAMP_MIN_Q12 ? CFG_RAMP_MIN_Q12 : evenQ8 >> 8;
            return near;
        }
        even = false;
        if (ma > limitMa) {
            rateQ12 -= rateQ12 / 4u;
            rateQ12 = rateQ12 < CFG_RAMP_MIN_Q12 ? CFG_RAMP_MIN_Q12 : rateQ12;
        } else {
            rateQ12 += rateQ12 / (ma < limitMa / 2u ? (small ? CFG_RAMP_GROW_SOFT : CFG_RAMP_GROW_LOW) : CFG_RAMP_GROW_HIGH) + 1u;
            rateQ12 = rateQ12 > fit.capQ12 ? fit.capQ12 : rateQ12;
        }
        return near;
    }
    void stop() { fit.stop(); baseMa = 0u; seen = even = false; ownQ8 = 0; refMv = still = 0u; rateQ12 = rateQ12 > CFG_RAMP_START_Q12 ? CFG_RAMP_START_Q12 : rateQ12; }   /* the next ramp starts slow */
    uint32_t step(uint32_t full) const
    {
        const uint32_t s = (full * rateQ12) >> 12;
        return s == 0u ? 1u : s;
    }
};

/** The current limit holds OUT+ under the setpoint for good: the ramp rests near OUT+ instead of writing the DAC every tick.
 *  Each write costs three samples: 4 % lost and no current from `MEAS?` in CC [V] 26.546. */
struct RampPark {
    bool     on = false, held = false;
    uint32_t us = 0u, heldUs = 0u, ref = 0u, meanQ4 = 0u;

    void stop(uint32_t nowUs) { on = held = false; us = nowUs; meanQ4 = 0u; }
    /** OUT+ over 16 readings, 4 ms: a CC swing dips it by 0.24 V for 0.1 ms and still stands at one voltage [V] 26.546. */
    uint32_t mean(uint32_t mv)
    {
        meanQ4 = meanQ4 == 0u ? mv << 4 : meanQ4 + mv - (meanQ4 >> 4);
        return meanQ4 >> 4;
    }
    /** One look at the ramp, mv: the mean. lim: current near the limit and the setpoint ahead of OUT+. A load just under the
     *  limit follows the setpoint closely: there the ramp must go on. */
    bool update(uint32_t nowUs, bool lim, uint32_t mv)
    {
        if (lim) {
            held   = true;
            heldUs = nowUs;
        } else if (held && (uint32_t)(nowUs - heldUs) >= CFG_RAMP_HELD_US) {
            held = false;
        }
        const uint32_t off = mv > ref ? mv - ref : ref - mv;
        if (!held || off > CFG_RAMP_PARK_MV) {
            on  = false;
            us  = nowUs;
            ref = mv;
        } else if ((uint32_t)(nowUs - us) >= CFG_RAMP_PARK_US) {
            on = true;
        }
        return on;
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

/** The setpoint's rise starts and stops softly. VsetShape makes 9 times as much of every sudden change of its speed, and the
 * capacitor's current jumps by that. Slower at the limit goes at once: that protects. */
struct RampEase {
    uint32_t v    = 0u;   /* speed, codes x 16 a tick */
    uint32_t part = 0u;
    uint32_t a    = CFG_RAMP_EASE_Q4;   /* 0 = off (console: vset ease) */

    void     stop() { v = part = 0u; }
    uint32_t step(uint32_t most, uint32_t left)   /* codes this tick; left > 0 */
    {
        if (a == 0u) {
            return most;
        }
        const uint32_t top = most << 4;
        const uint32_t way = 2u * a * (left << 4);   /* slowing down from v takes v (v + a) / 2a */
        if ((v + a) * (v + 2u * a) <= way) {
            v += a;
        } else if (v > a && v * (v + a) > way) {
            v -= a;
        } else if (v < a) {
            v = a;
        }
        v = v > top ? top : v;
        const uint32_t q = v + part;
        part = q & 15u;
        return q >> 4 == 0u ? 1u : q >> 4;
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

/** The OUT+ buffer against the charge pump, which stands on the real output: no lead, device or switch takes part. */
enum class PumpLook : uint8_t { None, Good, High };
inline PumpLook pumpLook(bool have, bool sat, uint32_t pumpMv, uint32_t outMv)
{
    return !have ? PumpLook::None : sat || pumpMv > outMv + CFG_SELFTEST_PUMP_MAX_MV ? PumpLook::High : PumpLook::Good;
}

/** Self-test with K1 closed, cal switch still open (taps, uV). Without leads the 10 M holds SENSE+ on the OUT+ buffer: Near.
 *  A drop can only come from connected leads, and then SENSE+ is a reading of its own: no need to close the switch onto it.
 *  A dead buffer reads low, so SENSE+ over OUT+ is never a lead drop. */
enum class LeadLook : uint8_t { Near, Drop, Bad };
inline LeadLook leadLook(int32_t senseUv, int32_t outUv, uint32_t limUv, uint32_t maxDropUv)
{
    const int32_t d = outUv - senseUv;
    if (d <= (int32_t)limUv && d >= -(int32_t)limUv) {
        return LeadLook::Near;
    }
    return d > 0 && d <= (int32_t)maxDropUv ? LeadLook::Drop : LeadLook::Bad;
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
        if (!run || (int32_t)(nowMs - sinceMs) < 0) {   /* a measurement from before the first one counts from its own time */
            run     = true;
            sinceMs = nowMs;
        }
        return (uint32_t)(nowMs - sinceMs) >= minMs;
    }
};

/* PG_LMR low, supply lost or VPRE only too high? VPRE follows OUT+ down (short, load snapping on, CC) no faster than the
 * load empties its capacitors. OUT+ from its last height down to now is that charge; once the load has drawn it, or
 * after maxMs, a PG_LMR still low is a lost supply. nC = uA x ms = uF x mV. */
struct VpreHigh {
    uint32_t peakMv, peakMs, lastMs, fromMs, nC;
    bool     low;
    bool     explained(uint32_t now, bool pgLow, uint32_t outMv, uint32_t ua, uint32_t uF, uint32_t holdMs, uint32_t maxMs)
    {
        const uint32_t dt = now - lastMs;
        lastMs = now;
        if (outMv >= peakMv || (!pgLow && now - peakMs > holdMs)) {
            peakMv = outMv;
            peakMs = now;
        }
        if (!pgLow) {
            low = false;
            return false;
        }
        if (!low) {
            low    = true;
            fromMs = now;
            nC     = 0u;
        } else if (nC < 0x40000000u) {
            nC += (ua > 5000000u ? 5000000u : ua) * (dt > 100u ? 100u : dt);
        }
        return nC < uF * (peakMv - outMv) && now - fromMs < maxMs;
    }
};

/* How often and how long the current limit had the output. Every reading counts, none is averaged further. */
class LimitCount {
public:
    void sample(bool on, uint32_t dtUs)
    {
        if (on) {
            m_n += m_in ? 0u : 1u;
            m_in   = true;
            m_free = 0u;
            m_us += dtUs <= CFG_LIMIT_DT_MAX_US ? dtUs : 0u;
        } else if (m_in) {
            m_free += dtUs;
            m_in = m_free < CFG_LIMIT_GAP_US;
        }
    }
    uint32_t n() const { return m_n; }
    uint64_t us() const { return m_us; }

private:
    uint64_t m_us = 0u;
    uint32_t m_n = 0u, m_free = 0u;
    bool     m_in = false;
};

}  // namespace ProtectLogic
