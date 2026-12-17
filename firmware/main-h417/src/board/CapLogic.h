/*
 * board/CapLogic.h - the current the board's own output capacitor takes, so a reading can be the DUT's alone.
 *
 * The 47 uF sits on OUT+ behind the shunts. Two parts:
 *   soaking   an electrolytic takes charge for a minute after a step: kN branches, each nf[k] through a time constant.
 *             Branch k holds nf[k] x v[k], and v[k] follows OUT+ with tau k.
 *   charging  nf[kN] x 10 nF x the move of OUT+, only while it really moves: noise on OUT+ would read as current.
 * Both are kept as a charge, so the mean over any aperture is the charge at its end minus the charge at its start.
 * The branches follow u = V + V^2 x 0.03: an electrolytic soaks more at a higher voltage. The last four follow OUT+ with
 * kPlayUv of play: the capacitor has hysteresis, a step back takes less than a step on [V] 26.131.
 * While it charges, up to 45 mA have to come out to a few uA, so every step is corrected on its own (Clean): current and
 * OUT+ from the same samples.
 * Pure: also built by test/cal_test.cpp.
 */
#pragma once

#include <stdint.h>

namespace CapLogic {

constexpr uint8_t  kS = 6u;    /* straight branches */
constexpr uint8_t  kN = 10u;   /* and the ones with play */
constexpr int32_t  kPlayUv = 3000000;
constexpr uint32_t kTauUs[kN] = {20000u, 60000u, 200000u, 600000u, 2000000u, 6000000u, 20000u, 60000u, 200000u, 600000u};
/* 2^32 / tau: the share of the way per microsecond */
constexpr uint32_t kPerUs[kN] = {214748u, 71583u, 21475u, 7158u, 2147u, 716u, 214748u, 71583u, 21475u, 7158u};

struct Model {
    int32_t v[kN];      /* branch voltages, uV x 64 */
    int32_t play;       /* OUT+ with play, uV */
    int32_t lastUv;
    int32_t moveUv;     /* of OUT+ over the last step, 0 = standing still */
    int32_t lastVc;     /* on the capacitor itself, behind its series resistance */
    uint32_t tailUs;    /* over 0: charging */
    int64_t q;          /* charge that went through the shunt, nF x uV = fC */
    int32_t na;         /* over the last step */

    static int32_t curve(int32_t uv) { return (uv + (int32_t)(((int64_t)uv * uv) >> 25)) * 64; }   /* 15.2 V: 1.42e9 */

    /* OUT+ over the last dtUs. source: the LDO is on, so the charge comes through the shunt. moving: the setpoint is on its
     * way, so the current starts before OUT+ shows it. */
    void step(const int16_t *nf, int32_t outUv, uint32_t dtUs, bool source, bool moving, int32_t minUv, uint32_t tail, int32_t lagUs)
    {
        play = play < outUv - kPlayUv ? outUv - kPlayUv : play > outUv + kPlayUv ? outUv + kPlayUv : play;
        const int32_t xs = curve(outUv), xp = curve(play);
        int64_t       dq = 0;
        for (uint8_t k = 0u; k < kN; k++) {
            const int32_t x = k < kS ? xs : xp;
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
        moveUv = d > minUv || d < -minUv ? d : 0;
        if (moveUv != 0 || moving) {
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

/* The DUT's current, step by step. What the model cannot know right after a step is an allowance, so much per volt moved,
 * fading with kSlackUs. A reading within it is shown as the current before the step; what exceeds it is shown nearly
 * whole: e - b^2 / e. So nothing jumps when it has faded, and a real load shows at once [V] 26.132. */
constexpr uint8_t  kSlack = 3u;
constexpr uint32_t kSlackUs[kSlack] = {12000u, 60000u, 900000u};

struct Band {
    int32_t  na;                /* the range's own error while charging */
    int32_t  pm;                /* of the charging current, 1/1000 */
    int32_t  accPm;             /* of its change since the last step */
    int32_t  perV[kSlack];      /* allowance, nA per volt moved */
    int32_t  armNa;             /* from the moment the setpoint starts to move */
    int32_t  floorNa;           /* where LOW ends at this OUT+ */
    int32_t  quietNa;           /* an allowance under this is none */
    uint32_t recover;           /* steps INA240 needs to come back from its floor */
};

struct Clean {
    int32_t  lastNa;
    int32_t  hold;              /* the DUT's current before the step */
    int32_t  na;
    int32_t  lastCap;
    int32_t  slack[kSlack];
    uint32_t n;                 /* steps outside the band */
    uint32_t after;
    int32_t  recent;            /* the last clean readings, 16 ms */
    int32_t  ref;               /* ... when the step began, and OUT+ then, mV */
    uint32_t refMv;
    uint32_t prevMv;            /* OUT+ of the last step, mV */
    bool     was;               /* the setpoint was moving */

    /* Most loads take less at a lower voltage: while OUT+ falls LOW is at its floor, so the current follows OUT+ down [V] 26.133. */
    void follow(uint32_t mv)
    {
        if (refMv >= 200u) {
            const uint32_t q12 = (mv < 20000u ? mv : 20000u) * 4096u / refMv;
            const int32_t  k   = (int32_t)(q12 < 4096u ? q12 : 4096u);
            hold = ref / 4096 * k + ref % 4096 * k / 4096;
        }
    }

    /* iNa: mean of every sample of the step. have: there were any. low: only LOW ones. mixed: more than one range, so the
     * step holds a range change. */
    void step(int32_t iNa, bool have, bool low, bool mixed, bool moving, const Model &m, const Band &b, uint32_t dtUs)
    {
        const bool    ramp = m.tailUs != 0u;
        const int32_t old = mag(lastCap), is = mag(m.na), acc = mag(m.na - lastCap);
        lastCap = m.na;
        const uint32_t mv = (uint32_t)(m.lastUv > 0 ? m.lastUv : 0) / 1000u;
        if (moving && !was) {   /* OUT+ of the step before: in this one it may already have moved */
            ref   = recent;
            refMv = prevMv != 0u ? prevMv : mv;
            hold  = ref;
        }
        was    = moving;
        prevMv = mv;
        const bool clip = have && low && (iNa <= b.floorNa + 1500 || (ramp && hold + m.na - acc < b.floorNa));
        if (clip && m.moveUv != 0) {   /* only while LOW cannot read: a reading is never overridden */
            follow(mv);
        }
        after = clip ? b.recover : (after != 0u ? after - 1u : 0u);
        int32_t allow = 0;
        const uint32_t dt = dtUs < 5000u ? dtUs : 5000u;
        for (uint8_t k = 0u; k < kSlack; k++) {
            if (!clip || m.moveUv != 0) {   /* at the floor nothing is learned, so nothing fades */
                slack[k] -= (int32_t)((uint32_t)slack[k] * dt / kSlackUs[k]);
            }
            slack[k] += mag(m.moveUv) / 1000 * b.perV[k] / 1000;
            allow += slack[k];
        }
        if (moving && slack[0] < b.armNa) {
            allow += b.armNa - slack[0];
            slack[0] = b.armNa;
        }
        if (!have || clip || (ramp && (after != 0u || mixed))) {
            na     = hold;
            lastNa = have && !clip ? iNa : hold + m.na;   /* what went through the shunt */
            return;
        }
        const int32_t mean = ramp ? iNa / 2 + lastNa / 2 : iNa;   /* the same centre as a difference of two OUT+ means */
        lastNa = iNa;
        const int32_t q = mean - m.na;
        if (!moving && m.moveUv == 0 && slack[0] < 1000) {
            recent += (q - recent) / 16;
        }
        if (!ramp && allow < b.quietNa) {
            na = q;
            hold = recent;
            n  = 0u;
            return;
        }
        const int32_t band = allow + (ramp ? b.na + (is > old ? is : old) / 1000 * b.pm + acc / 1000 * b.accPm : 0);
        const int32_t e = q - hold, d = mag(e);
        n = d <= band ? 0u : n + 1u;
        if (n == 0u || (ramp && n < 2u)) {   /* a load change lasts 2 ms: one step alone is the ramp's own jerk [V] 26.130 */
            na = hold;
            return;
        }
        const int32_t r   = (int32_t)(((uint32_t)band << 4) / ((uint32_t)(d >> 4) + 1u));   /* band / d x 256, band under 2^28 */
        const int32_t off = (band >> 8) * r + (((band & 255) * r) >> 8);
        na = hold + (e < 0 ? -(d - off) : d - off);
        if (ramp && d > 8 * band) {   /* a load far over it: the new level to hold */
            hold = ref = recent = q;
            refMv = mv;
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
