/*
 * board/CapLogic.h - the current the board's own output capacitor takes, so a reading can be the DUT's alone.
 *
 * The 47 uF sits on OUT+ behind the shunts. Two parts:
 *   soaking   an electrolytic takes charge for a minute after a step: kN branches, each nf[k] through a time constant.
 *             Branch k holds nf[k] x v[k], and v[k] follows OUT+ with tau k.
 *   charging  nf[kN] x 10 nF x the move of OUT+, only while it really moves: noise on OUT+ would read as current.
 * Both are kept as a charge, so the mean over any aperture is the charge at its end minus the charge at its start.
 * The branches follow u = V + V^2 x 0.03: an electrolytic soaks more at a higher voltage.
 * While it charges, up to 45 mA have to come out to a few uA, so every step is corrected on its own (Clean): current and
 * OUT+ from the same samples.
 * Pure: also built by test/cal_test.cpp.
 */
#pragma once

#include <stdint.h>

namespace CapLogic {

constexpr uint8_t  kN = 7u;
constexpr uint32_t kTauUs[kN] = {20000u, 60000u, 200000u, 600000u, 2000000u, 6000000u, 20000000u};
/* 2^32 / tau: the share of the way per microsecond */
constexpr uint32_t kPerUs[kN] = {214748u, 71583u, 21475u, 7158u, 2147u, 716u, 215u};

struct Model {
    int32_t v[kN];      /* branch voltages, uV x 64 */
    int32_t lastUv;
    int32_t lastVc;     /* on the capacitor itself, behind its series resistance */
    uint32_t tailUs;    /* over 0: charging */
    int64_t q;          /* charge that went through the shunt, nF x uV = fC */
    int32_t na;         /* over the last step */

    /* OUT+ over the last dtUs. source: the LDO is on, so the charge comes through the shunt. */
    void step(const int16_t *nf, int32_t outUv, uint32_t dtUs, bool source, int32_t moveUv, uint32_t tail, int32_t lagUs)
    {
        const int32_t x  = (outUv + (int32_t)(((int64_t)outUv * outUv) >> 25)) * 64;   /* 15.2 V: 1.42e9 */
        int64_t       dq = 0;
        for (uint8_t k = 0u; k < kN; k++) {
            uint32_t sub = dtUs, n = 1u;
            while (sub > kTauUs[k] / 4u && n < 16u) {   /* a gap in the samples: in parts, so the curve stays right */
                sub >>= 1;
                n <<= 1;
            }
            const int32_t v0 = v[k];
            if (sub > kTauUs[k] / 4u) {
                v[k] = x;
            } else {
                const uint32_t a = kPerUs[k] * sub;
                const uint32_t s = a - (uint32_t)(((uint64_t)a * a) >> 33);   /* 1 - e^-a */
                for (; n != 0u; n--) {
                    v[k] += (int32_t)(((int64_t)(x - v[k]) * (int64_t)s) >> 32);
                }
            }
            dq += (int64_t)(v[k] - v0) * nf[k];
        }
        dq >>= 6;
        const int32_t d = outUv - lastUv;
        lastUv = outUv;
        if (d > moveUv || d < -moveUv) {
            tailUs = tail;
        } else {
            tailUs = tailUs > dtUs ? tailUs - dtUs : 0u;
        }
        const int32_t vc = outUv - (int32_t)((int64_t)d * lagUs / (int32_t)(dtUs > 100u ? dtUs : 100u));
        if (tailUs != 0u) {
            dq += (int64_t)(vc - lastVc) * ((int32_t)nf[kN] * 10);
        }
        lastVc = vc;
        if (!source) {
            dq = 0;
        }
        q += dq;
        na = meanNa(dq, dtUs);
    }

    /* fC over microseconds is nA. At most 15.2 V x 48 uF, so 32 bits hold it in units of 1024 fC. */
    static int32_t meanNa(int64_t dq, uint32_t us)
    {
        if (us == 0u) {
            return 0;
        }
        const bool     neg = dq < 0;
        const uint32_t u   = (uint32_t)((neg ? -dq : dq) >> 10);
        const uint32_t whole = u / us, rest = u % us;
        const uint32_t r   = whole * 1024u + (us <= 4000000u ? rest * 1024u / us : 0u);
        return neg ? -(int32_t)r : (int32_t)r;
    }
};

/* The DUT's current, step by step. */
struct Band {
    int32_t  na;      /* the range's own error */
    int32_t  pm;      /* of the charging current, 1/1000 */
    int32_t  accPm;   /* of its change since the last step */
    uint32_t steps;   /* a change must last this long */
};

struct Clean {
    int32_t  lastNa;
    int32_t  hold;      /* the DUT's current before the ramp */
    int32_t  na;
    int32_t  lastCap;
    int32_t  p1, p2;    /* the two steps before: a ramp shows in the current before OUT+ has moved by moveUv */
    uint32_t n;         /* steps outside the band */

    /* iNa: mean of every sample of the step. have: there were any. atFloor: LOW reads no lower, so the rest is unknown.
     * low: only LOW samples. While OUT+ falls LOW is at its floor for part of the step, and the mean does not show it. */
    void step(int32_t iNa, bool have, bool atFloor, bool low, const Model &m, const Band &b)
    {
        const bool    ramp = m.tailUs != 0u;
        const int32_t mean = ramp ? iNa / 2 + lastNa / 2 : iNa;   /* the same centre as a difference of two OUT+ means */
        const int32_t was  = mag(lastCap), is = mag(m.na), acc = mag(m.na - lastCap);
        lastCap = m.na;
        if (!have || (atFloor && m.na <= 0) || (ramp && low && m.na < -b.na)) {
            na     = hold;
            lastNa = hold + m.na;   /* what went through the shunt */
            return;
        }
        lastNa = iNa;
        na     = mean - m.na;
        if (!ramp) {
            hold += (p2 - hold) / 8;
            p2 = p1;
            p1 = na;
            n  = 0u;
            return;
        }
        const int32_t d = mag(na - hold), band = b.na + (is > was ? is : was) / 1000 * b.pm + acc / 1000 * b.accPm;
        n = d < band ? 0u : n + 1u;
        if (n < b.steps) {
            na = hold;
        } else {
            hold = p1 = p2 = na;
        }
    }

    static int32_t mag(int32_t v) { return v < 0 ? -v : v; }
};

/* Standing still. LOW bottoms out at its floor: a negative capacitor current hides there, and taking it off would show a load. */
inline int32_t clean(int32_t na, int32_t capNa, bool atFloor)
{
    return atFloor && capNa <= 0 ? 0 : na - capNa;
}

}  // namespace CapLogic
