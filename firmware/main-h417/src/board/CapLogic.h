/*
 * board/CapLogic.h - the current the board's own output capacitor takes, so a reading can be the DUT's alone.
 *
 * The 47 uF sits on OUT+ behind the shunts. Two parts:
 *   soaking   an electrolytic takes charge for minutes after a step: kN branches, 20 ms to 30 s, then the tail row. Branch
 *             k follows OUT+ with tau k and takes nf[2k] x its change while it rises, nf[2k + 1] while it falls (a step
 *             back soaks differently) [V] raw-3/4/5 fit, `S19-data/f3c.nf.txt`.
 *   charging  nf[2 kN] x 10 nF x the move of OUT+, only while it really moves: noise on OUT+ would read as current.
 * Both are kept as a charge, so the mean over any aperture is the charge at its end minus the charge at its start.
 * The branches follow u = V + V^2 x 0.03: an electrolytic soaks more at a higher voltage.
 * While it charges, up to 45 mA have to come out to a few uA, so every step is corrected on its own (Clean): current and
 * OUT+ from the same samples.
 * Pure: also built by test/cal_test.cpp.
 */
#pragma once

#include <stdint.h>

namespace CapLogic {

constexpr uint8_t  kN  = 8u;            /* branches */
constexpr uint8_t  kNf = 2u * kN + 1u;  /* up and down per branch, then the capacitor */
constexpr uint32_t kTauUs[kN] = {20000u, 60000u, 200000u, 600000u, 2000000u, 6000000u, 12000000u, 30000000u};   /* 30 s: spare, nf 0 (a free fit of it is ill-conditioned) */
/* 2^32 / tau: the share of the way per microsecond */
/* Standing still, OUT+ still wanders 30-100 uV and the capacitor takes C x dV/dt through the shunt: 20-50 nA rms per
 * 100 ms, the jagged line. Taken out with OUT+ through an 8 ms low-pass (single 1 ms means are too noisy): 40 uF fits
 * best, 20.7 -> 10.7 nA at 1 V, 22.6 -> 15 at 5 V [V] raw-4 */
constexpr int32_t  kStillNf = 40000;
constexpr uint32_t kStillShift = 13u;   /* 8.2 ms */
inline int32_t     g_stillNf = kStillNf;   /* 'cal still <nF>' for A/B on the bench */
constexpr uint32_t kPerUs[kN] = {214748u, 71583u, 21475u, 7158u, 2147u, 716u, 358u, 143u};
/* The soak has no last time constant: it falls as 1 / t^1.1 for minutes. After an 11 V step 250 nA are left at 20 s, 76 at
 * 60 s, 20 at 200 s [V] 26.182, raw-10. So the last branch (30 s) is the first of a row, each 3 x slower, up to 40 minutes.
 * Its weight nf[2 kN - 2], nf[2 kN - 1] is the row's: the others take kTailQ8 / 256 of it, 3^-0.1 per place (that law). */
constexpr uint8_t  kTail = 4u;
constexpr uint32_t kTailUs[kTail]    = {90000000u, 270000000u, 810000000u, 2430000000u};
constexpr uint32_t kTailPerQ8[kTail] = {12217u, 4072u, 1357u, 452u};   /* 2^40 / tau */
constexpr int32_t  kTailQ8[kTail]    = {229, 205, 184, 165};

struct Model {
    int32_t v[kN];      /* branch voltages, uV x 64 */
    int32_t vt[kTail];  /* the tail row */
    int32_t lastUv;
    int32_t moveUv;     /* of OUT+ over the last step, 0 = standing still */
    int32_t lastVc;     /* on the capacitor itself, behind its series resistance */
    int32_t vf;         /* OUT+ through the 8 ms low-pass, uV */
    int32_t lastVf;
    bool    vfOk;
    uint32_t tailUs;    /* over 0: charging */
    int64_t q;          /* charge that went through the shunt, nF x uV = fC */
    int32_t na;         /* over the last step */
    int32_t back;       /* the branches alone over the last step, LDO on or off: with it off the capacitor still gives back */

    static int32_t curve(int32_t uv) { return (uv + (int32_t)(((int64_t)uv * uv) >> 25)) * 64; }   /* 15.2 V: 1.42e9 */

    /* OUT+ over the last dtUs. source: the LDO is on, so the charge comes through the shunt. moving: the setpoint is on its
     * way, so the current starts before OUT+ shows it. */
    void step(const int16_t *nf, int32_t outUv, uint32_t dtUs, bool source, bool moving, int32_t minUv, uint32_t tail, int32_t lagUs)
    {
        const int32_t xs = curve(outUv);
        int64_t       dq = 0;
        for (uint8_t k = 0u; k < kN; k++) {
            const int32_t x = xs;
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
            dq += (int64_t)(v[k] - v0) * nf[2u * k + (v[k] < v0 ? 1u : 0u)];
        }
        for (uint8_t j = 0u; j < kTail; j++) {
            uint32_t sub = dtUs, n = 1u;
            while (sub > kTailUs[j] / 4u && n < 16u) {
                sub >>= 1;
                n <<= 1;
            }
            const int32_t v0 = vt[j];
            if (sub > kTailUs[j] / 4u) {
                vt[j] = xs;
            } else {
                const uint32_t a = (uint32_t)(((uint64_t)kTailPerQ8[j] * sub) >> 8);   /* at most a quarter: under 2^30 */
                const uint32_t s = a - (uint32_t)(((uint64_t)a * a) >> 33);
                for (; n != 0u; n--) {
                    vt[j] += (int32_t)(((int64_t)(xs - vt[j]) * (int64_t)s) >> 32);
                }
            }
            dq += (int64_t)(vt[j] - v0) * ((nf[2u * kN - (vt[j] < v0 ? 1u : 2u)] * kTailQ8[j]) >> 8);
        }
        dq >>= 6;
        back = meanNa(dq, dtUs);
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
            dq += (int64_t)(vc - lastVc) * ((int32_t)nf[2u * kN] * 10);
        }
        lastVc = vc;
        if (!vfOk) {
            vf = lastVf = outUv;
            vfOk = true;
        }
        vf += (int32_t)(((int64_t)(outUv - vf) * (dtUs < (1u << kStillShift) ? dtUs : (1u << kStillShift))) >> kStillShift);
        if (tailUs == 0u) {
            dq += (int64_t)(vf - lastVf) * g_stillNf;
        }
        lastVf = vf;
        if (!source) {
            dq = 0;
        }
        q += dq;
        na = meanNa(dq, dtUs);
    }

    /* Start: at rest at the voltage found. A restart does not empty the capacitor. */
    void rest(int32_t outUv)
    {
        const int32_t xs = curve(outUv);
        for (int32_t &x : v) {
            x = xs;
        }
        for (int32_t &x : vt) {
            x = xs;
        }
        lastUv = lastVc = vf = lastVf = outUv;
        vfOk   = true;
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
                /* rounded up: rounded down, 500 nA x 1 ms / 900 ms is 0 and the allowance never ends, so the reading
                 * stayed on the step tracker for good (170 nA low with K1 closed) [V] zcap-2 */
                slack[k] -= (int32_t)(((uint32_t)slack[k] * dt + kSlackUs[k] - 1u) / kSlackUs[k]);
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
