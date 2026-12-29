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

#include "board/CreepLogic.h"

namespace CapLogic {

constexpr uint8_t  kN  = 8u;            /* branches */
constexpr uint8_t  kNf = 2u * kN + 1u;  /* up and down per branch, then the capacitor */
inline constexpr uint32_t kTauUs[kN] = {20000u, 60000u, 200000u, 600000u, 2000000u, 6000000u, 12000000u, 30000000u};   /* 30 s: spare, nf 0 (a free fit of it is ill-conditioned) */
/* 2^32 / tau: the share of the way per microsecond */
/* Standing still, OUT+ still wanders 30-100 uV and the capacitor takes C x dV/dt through the shunt: 20-50 nA rms per
 * 100 ms, the jagged line. Taken out with OUT+ through an 8 ms low-pass (single 1 ms means are too noisy). 44 uF: fitted
 * with two independent readings of OUT+, so its noise does not pull the value low, 41 to 47 uF at 1 to 15 V [V] 26.311 */
constexpr int32_t  kStillNf = 44000;
constexpr uint32_t kStillShift = 14u;   /* 16.4 ms: OUT+ for the standing-still term only, never the current */
inline int32_t     g_stillNf = kStillNf;   /* 'cal still <nF>' for A/B on the bench */
/* The current goes behind the same low-pass (pair): the capacitor term against the current as it is left 13 to 65 nA rms in
 * a 0.1 s reading, both 8 ms late 6 to 36 [V] 26.311. A current this many times the usual step between two 1 ms readings
 * away (8 sigma) is a load: a reading with one in it, or within 40 ms after it, is taken as before, nothing of it late. */
inline constexpr uint32_t kPerUs[kN] = {214748u, 71583u, 21475u, 7158u, 2147u, 716u, 358u, 143u};
/* The soak has no last time constant: it falls as 1 / t^1.1 for minutes. After an 11 V step 250 nA are left at 20 s, 76 at
 * 60 s, 20 at 200 s [V] 26.182, raw-10. So the last branch (30 s) is the first of a row, each 3 x slower, up to 40 minutes.
 * Its weight nf[2 kN - 2], nf[2 kN - 1] is the row's: the others take kTailQ8 / 256 of it, 3^-0.1 per place (that law). */
constexpr uint8_t  kTail = 4u;
inline constexpr uint32_t kTailUs[kTail]    = {90000000u, 270000000u, 810000000u, 2430000000u};
inline constexpr uint32_t kTailPerQ8[kTail] = {12217u, 4072u, 1357u, 452u};   /* 2^40 / tau */
inline constexpr int32_t  kTailQ8[kTail]    = {229, 205, 184, 165};
/* The soak is modelled within a share of itself and no closer: it is not proportional to the step (small steps soak 10
 * to 30 % more per volt than big ones), steps down give back up to 68 % more than modelled at a low voltage, steps up
 * are within 26 % [V] capraw on raw-9 to raw-12 (26.209). After a 5 V step it is 30 uA at 0.1 s, 3 uA at 1 s, 250 nA at
 * 10 s, 35 nA at 30 s, so the miss is uA in the first second (the spikes at every step) and tens of nA for half a minute.
 * Whatever the reading does inside that share of the branches' gross current cannot be told from the capacitor, so it is
 * the capacitor's: the reading stays at the value from before the step. A change over the share is shown nearly whole
 * (d - b^2 / d, the step allowance's law), so a load that changes still shows. The cost: a change of the DUT smaller
 * than the band shows only when the band has shrunk to it (after a 2 V step up: 160 nA at 1 s, 60 at 4 s, 15 at 20 s). */
constexpr int32_t  kSoakUpPm    = 350;   /* 1/1000 of the gross soak current of the branches that rise ... */
constexpr int32_t  kSoakDownPm  = 900;   /* ... and of those that fall: a step down at a low voltage gives back up to 68 % more than modelled */
constexpr int32_t  kSoakDeepPm  = 800;   /* ... of both after OUT+ was taken to 0 V and back: +0.5 to +0.8 uA over the curve for 10 s [V] 26.236, zreplay-5, -6 */
constexpr uint32_t kDeepMv      = 200u;  /* under this the capacitor counts as emptied */
constexpr int32_t  kSoakQuietNa = 2;     /* a band under this is none */
/* OUT+ is never still: its 1 ms means differ 0.05 mV rms at 1 V and 0.11 at 15 V [V] raw-10, and a DUT's own load steps
 * move it by mV. The fast branches follow all of that, a few nA at rest: counted, the band would hover at its threshold
 * and never shut. A branch nearer to OUT+ than this is at rest for the band: 2 mV at 15 V, 3.7 mV at 1 V. What it leaves
 * out is under 3 nA per branch from 0.6 s on, while the slower ones still carry far more. */
constexpr int32_t  kGrossDead   = 250000;   /* curve units */
/* A band well over the reading's noise is applied to every 1 ms reading on its own, so the line stands still. Under that
 * the noise would carry a drift through it: the drift is then a mean, long enough to tell it from the noise
 * (2 x (jitter / band)^2 ms), and only the drift is taken off. */
constexpr int32_t  kLawJit      = 3;     /* band over this many times the jitter of two readings: each reading on its own */
constexpr uint32_t kDriftMin    = 14u;   /* 16 ms: the drift mean at its shortest. 8 ms halves what is left after a small step down (+10 nA for
                                           * 0.5 s) but its own noise then crosses the band: 30 nA instead of 16 at 2 s [V] capraw, 26.210 */
constexpr uint32_t kDriftMax    = 20u;   /* 1 s: at its longest */
constexpr int32_t  kOutBands    = 8;     /* a drift is followed up to this many bands: over it it is a load */
constexpr uint32_t kCalmShift   = 21u;   /* 2.1 s: the calm mean */
constexpr int32_t  kCalmNa      = 100;   /* the newest readings within this and the jitter of the calm mean: the DUT stood still */
/* Under about 2 V the capacitor soaks more per volt than the curve says, up and down: off -> 2 V leaves +57 nA at 3 to 5 s
 * and +27 at 8 to 12 s, 2 -> 0.5 V -74 and -22, the same after 40 s or 12 min off [V] zon-1, 26.221. So the curve gets a
 * part that rises g_lowUv over the first 2.1 V (a parabola, flat from there on) and none above: steps over 2.1 V stay as fitted. */
constexpr uint32_t kJumpLoMv = 3200u;   /* the INA bias jump (3.283 to 3.296 V) with room for OUT+ on its way */
constexpr uint32_t kJumpHiMv = 3400u;
constexpr uint32_t kJumpHoldUs = 300000u;   /* OUT+ smoothed over 16 steps, then settled steps: the side is read well inside this */
constexpr uint32_t kJumpTailUs = 30000u;    /* ... and this long after OUT+ has left the zone: a stop at 3.45 or 3.60 V reached fast from 2 V showed -1.35 uA
                                             * in one reading on every repeat (45 uA for 3 ms, the side still being read) [V] 26.286 */
constexpr int32_t  kPushNa = 200000;   /* half the LOW range's upper limit (400 uA) */
constexpr int32_t  kLowTopNa = 500000;   /* over the LOW range's upper limit (400 uA) with margin */
constexpr uint32_t kLowShift = 21u;   /* 2.097 V */
constexpr int32_t  kLowUv    = 330000;   /* off -> 2 V: +225 nA at 0.5 to 1 s without it, about +20 with [V] zon-5, 26.222 */
inline int32_t     g_lowUv   = kLowUv;   /* 'cal low <uV>' on the bench, not saved */
/* ... and how much of it each branch takes, 1/256: after 3 s at 0 V the return to 5 V read -41 nA at 1 to 2 s and +47 nA at
 * 4 to 15 s with one share for all [V] 26.246, zdeep-1 */
inline int16_t     g_lowQ8[kN] = {256, 256, 256, 256, 256, 256, 256, 256};   /* 'cal lowb <branch> <1/256>' on the bench, not saved */
/* Near 0 V the capacitor gives up what it soaked far faster than its branches say: 13.2 V -> 5 V leaves under 12 nA
 * after 4 s, the same with 3 s at 0 V between +1416 nA at 0.2 s and +140 at 8 to 15 s [V] 26.247, zdeep-13to5. Under
 * kEmptyUv every branch and the tail row run this many times faster; that charge does not pass the shunt, so it is not
 * counted as current. It grows with the square of what the branch holds (1.2 x at 13.2 V, 0.12 x at 5 V): the same from
 * 5 V needs none, a plain factor read -260 nA there [V] zdeep-x1-z3-from5 */
constexpr int32_t  kEmptyUv = 200000;
inline uint16_t    g_emptyX = 3u;   /* 'cal empty <times>' on the bench, not saved; 0 = off. 3: 11.4 V, 2 s off, on at 5 V reads -15 to +14 nA
                                    * from 1 s on, +237 to +510 without [V] 26.253, zrestart-1 and -3 */
/* ... and the slow branches (6 s on) and the tail row this many times faster whatever they hold: after 30 s off the
 * reading at 5 V rose to +110 nA in 14 s and stood at +150 after the next visits [V] 26.247, zreplay-40; the fast ones
 * must not, they read -260 nA with it [V] zdeep-x1-z3-from5 */
constexpr uint8_t  kEmptySlow = 5u;
inline uint16_t    g_emptyS = 0u;   /* 'cal empty <square> <slow>' on the bench, not saved; 0 = off */
/* The first second after a step (owner 12-19, run log 26.293): the branches of 20 ms to 0.6 s and the charging term left 3 to
 * 10 uA in the first 0.1 s on raw records they were not fitted on. In their place kLin plain branches, 3 ms to 1.4 s, on OUT+
 * itself (no curve), one weight each; the branches from g_linFrom on, the tail row and the standing-still
 * term stay as they are. 'cal lin 0|1' on the bench, not saved. */
constexpr uint8_t  kLin     = 9u;
inline uint8_t     g_linFrom = 2u;   /* the branches from 0.2 s on stay; 'cal lin 1 <from>' on the bench */
inline constexpr uint32_t kLinTauUs[kLin] = {3000u, 6500u, 14000u, 30000u, 65000u, 140000u, 300000u, 650000u, 1400000u};
inline constexpr uint32_t kLinPerUs[kLin] = {1431656u, 660764u, 306783u, 143166u, 66076u, 30678u, 14317u, 6608u, 3068u};   /* 2^32 / tau */
inline int32_t     g_linW[kLin] = {0, 0, 19482, 6460, 12668, -1818, 0, 0, 0};   /* nA per V a branch is behind OUT+; 'cal linw <branch> <nA/V>'. 14 to 140 ms, fitted on 8 raw records (26.298) */
/* Turning-point term (26.303): the ceramic's fast response grows with the distance OUT+ has travelled since it last
 * changed direction (single steps from rest read low, a staircase the same way reads high). The same plain branches,
 * driven by the signed square of that distance: q = q at the turn +- (OUT+ - turning point)^2, in uV^2 / 2^20. A turn
 * counts once OUT+ has come back kHysDbUv from its extreme. The turning point fades: it follows OUT+ with 3 s, so long
 * stops count as rest (long-dwell staircases read wrong without it, 26.303). 'cal hys 0|1' on the bench, not saved;
 * with it on the plain branches take g_linWh. */
constexpr uint32_t kHysFadeQ32 = 1432u;   /* 2^32 / 3 s in us */
constexpr int32_t  kHysDbUv = 20000;
inline uint8_t     g_hys = 0u;
inline int32_t     g_linWh[kLin] = {0, 0, 33147, 7010, 5114, 308, 0, 0, 0};   /* nA per V, fitted with the term on 12 raw records */
inline int32_t     g_hysW[kLin]  = {0, 0, 2140, -1175, 1132, -256, 0, 0, 0};       /* nA per V^2; 'cal hysw <branch> <nA/V2>' */
inline uint8_t     g_lin = 1u;   /* plain branches on: better on all four step tests and on raw records [V] 26.298, 26.299 */
/* Creep branches (26.304, 26.305) in place of every branch above: the soak alone, the charging term and the standing-still
 * term stay. Settled reading 286 -> 66 nA rms on four raw records it was not fitted on. Both models run all the time, so the
 * switch takes effect at once. 'cal creep 0|1' on the bench, not saved. Default 1 (owner 12-22). Record N1, never fitted on: 1.5-3 s
 * after a step 276 -> 67 nA rms, 3-6 s 103 -> 29; still 0.5 to 1.1 uA just after a rise to 9-14.5 V [V] 26.307. */
inline uint8_t     g_creep = 1u;
inline int32_t     g_soakPm[2] = {0, 0};   /* off (owner 12-19: the reading is never held to cover a model error); 'cal soak <up> <down>' on the bench, not saved */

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
    int32_t up, down;   /* every branch and the tail row off its rest, each one's size added: those rising, those falling.
                         * Two steps that cancel still count */
    int32_t chg;        /* the charging part alone over the last step */
    int32_t lv[kLin];   /* the plain branches, uV x 64 */
    int32_t slow;       /* branches from g_linFrom on, tail row and standing-still term over the last step */
    int32_t lin;        /* the plain branches over the last step */
    int64_t hv[kLin];   /* the turning-point term's branches, uV^2 / 2^20 */
    int64_t hq0;        /* q less the present branch's own square */
    int32_t hT, hEx;    /* last turning point and the extreme since, uV */
    int32_t hDir;       /* +1 rising, -1 falling */
    int32_t hys;        /* the turning-point term over the last step */
    CreepLogic::Model cr;
    int32_t creep;      /* the creep model over the last step, charging and standing-still terms with it */
    int32_t full;       /* the model over the last step with every move of OUT+ in it, nA */
    int32_t br;         /* the branches alone, nA */

    static int32_t curve(int32_t uv)   /* 15.2 V: 1.42e9, the low part at most 1 V more: under 2^31 */
    {
        return (uv + (int32_t)(((int64_t)uv * uv) >> 25)) * 64 + lowPart(uv);
    }

    static int32_t lowPart(int32_t uv)   /* the low part alone, same unit */
    {
        int32_t low = g_lowUv;
        if (uv < (1 << kLowShift)) {
            const int32_t t = uv > 0 ? (1 << kLowShift) - uv : (1 << kLowShift);
            low -= (int32_t)(((((int64_t)t * t) >> kLowShift) * g_lowUv) >> kLowShift);
        }
        return low * 64;
    }

    /* OUT+ over the last dtUs. source: the LDO is on, so the charge comes through the shunt. moving: the setpoint is on its
     * way, so the current starts before OUT+ shows it. */
    void step(const int16_t *nf, int32_t outUv, uint32_t dtUs, bool source, bool moving, int32_t minUv, uint32_t tail, int32_t lagUs)
    {
        const int32_t xs = curve(outUv);
        const int32_t lp = lowPart(outUv);
        int64_t       dq = 0, dqs = 0, dg[2] = {0, 0};
        int64_t       dqc = cr.step(outUv, dtUs);
        const int64_t dqb = dqc;   /* the branches alone */
        for (uint8_t k = 0u; k < kN; k++) {
            const int32_t x = xs + (int32_t)(((int64_t)lp * (g_lowQ8[k] - 256)) >> 8);
            uint32_t sub = dtUs, n = 1u;
            while (sub > kTauUs[k] / 4u && n < 16u) {   /* a gap in the samples: in parts, so the curve stays right */
                sub >>= 1;
                n <<= 1;
            }
            const int32_t v0 = v[k];
            int32_t       rest = kGrossDead;   /* what the rest zone alone moves in this step */
            if (sub > kTauUs[k] / 4u) {
                v[k] = x;
            } else {
                const uint32_t a = kPerUs[k] * sub;
                const uint32_t s = a - (uint32_t)(((uint64_t)a * a) >> 33);   /* 1 - e^-a */
                rest = (int32_t)(((int64_t)kGrossDead * (int64_t)s) >> 32) * (int32_t)n;
                for (; n != 0u; n--) {
                    v[k] += (int32_t)(((int64_t)(x - v[k]) * (int64_t)s) >> 32);
                }
            }
            const int16_t w  = nf[2u * k + (v[k] < v0 ? 1u : 0u)];
            const int32_t dv = v[k] < v0 ? v0 - v[k] : v[k] - v0;
            dq += (int64_t)(v[k] - v0) * w;
            if (k >= g_linFrom) {
                dqs += (int64_t)(v[k] - v0) * w;
            }
            dg[v[k] < v0 ? 1 : 0] += (int64_t)(dv > rest ? dv - rest : 0) * (w < 0 ? -w : w);
        }
        for (uint8_t j = 0u; j < kTail; j++) {
            uint32_t sub = dtUs, n = 1u;
            while (sub > kTailUs[j] / 4u && n < 16u) {
                sub >>= 1;
                n <<= 1;
            }
            const int32_t v0 = vt[j];
            int32_t       rest = kGrossDead;
            if (sub > kTailUs[j] / 4u) {
                vt[j] = xs;
            } else {
                const uint32_t a = (uint32_t)(((uint64_t)kTailPerQ8[j] * sub) >> 8);   /* at most a quarter: under 2^30 */
                const uint32_t s = a - (uint32_t)(((uint64_t)a * a) >> 33);
                rest = (int32_t)(((int64_t)kGrossDead * (int64_t)s) >> 32) * (int32_t)n;
                for (; n != 0u; n--) {
                    vt[j] += (int32_t)(((int64_t)(xs - vt[j]) * (int64_t)s) >> 32);
                }
            }
            const int32_t w  = (nf[2u * kN - (vt[j] < v0 ? 1u : 2u)] * kTailQ8[j]) >> 8;
            const int32_t dv = vt[j] < v0 ? v0 - vt[j] : vt[j] - v0;
            dq += (int64_t)(vt[j] - v0) * w;
            dqs += (int64_t)(vt[j] - v0) * w;
            dg[vt[j] < v0 ? 1 : 0] += (int64_t)(dv > rest ? dv - rest : 0) * (w < 0 ? -w : w);
        }
        if (!source && (g_emptyX != 0u || g_emptyS != 0u) && outUv < kEmptyUv) {   /* only with the LDO off: with it on the full-scale
                                                                                      * test read 6 and 7 of 1056 over 200 nA, 4 without [V] 26.253 */
            for (uint8_t k = 0u; k < kN; k++) {
                const int64_t  h = v[k] >> 16;
                const uint64_t a = (((uint64_t)kPerUs[k] * dtUs * g_emptyX) >> 8) * (uint64_t)((h * h) >> 20) +
                                   (k >= kEmptySlow ? (uint64_t)kPerUs[k] * dtUs * g_emptyS : 0u);
                const uint32_t f = a > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)a;
                v[k] += (int32_t)(((int64_t)(xs - v[k]) * (int64_t)f) >> 32);
            }
            for (uint8_t j = 0u; j < kTail; j++) {
                const int64_t  h = vt[j] >> 16;
                const uint64_t a = (((((uint64_t)kTailPerQ8[j] * dtUs) >> 8) * g_emptyX) >> 8) * (uint64_t)((h * h) >> 20) +
                                   (((uint64_t)kTailPerQ8[j] * dtUs) >> 8) * g_emptyS;
                const uint32_t f = a > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)a;
                vt[j] += (int32_t)(((int64_t)(xs - vt[j]) * (int64_t)f) >> 32);
            }
        }
        dq >>= 6;
        dqs >>= 6;
        back = meanNa(g_creep != 0u ? dqb : dq, dtUs);   /* of the model in use: the auto-zero took the old branches' until 12-22 */
        up   = meanNa(dg[0] >> 6, dtUs);
        down = meanNa(dg[1] >> 6, dtUs);
        const int32_t d = outUv - lastUv;
        lastUv = outUv;
        moveUv = d > minUv || d < -minUv ? d : 0;
        if (moveUv != 0 || moving) {
            tailUs = tail;
        } else {
            tailUs = tailUs > dtUs ? tailUs - dtUs : 0u;
        }
        const int32_t vc = outUv - (int32_t)((int64_t)d * lagUs / (int32_t)(dtUs > 100u ? dtUs : 100u));
        chg = 0;
        if (tailUs != 0u) {
            const int64_t c = (int64_t)(vc - lastVc) * ((int32_t)nf[2u * kN] * 10);
            dq += c;
            dqc += c;
            dqs += c;   /* the charging current stays with the plain branches (26.294: without it the ramp read 200 uA and more) */
            chg = meanNa(c, dtUs);
        }
        lastVc = vc;
        if (!vfOk) {
            vf = lastVf = outUv;
            vfOk = true;
        }
        vf += (int32_t)(((int64_t)(outUv - vf) * (dtUs < (1u << kStillShift) ? dtUs : (1u << kStillShift))) >> kStillShift);
        if (tailUs == 0u) {
            dq += (int64_t)(vf - lastVf) * g_stillNf;
            dqs += (int64_t)(vf - lastVf) * g_stillNf;
            dqc += (int64_t)(vf - lastVf) * g_stillNf;
        }
        lastVf = vf;
        if (!source) {
            dq = 0;
            dqs = 0;
            dqc = 0;
        }
        q += g_creep != 0u ? dqc : dq;
        creep = meanNa(dqc, dtUs);
        full  = source ? meanNa(dqb + (int64_t)d * g_stillNf, dtUs) : 0;
        br    = source ? meanNa(dqb, dtUs) : 0;
        na = meanNa(dq, dtUs);
        slow = meanNa(dqs, dtUs);
        const int32_t xl = outUv * 64;
        int64_t       acc = 0, acch = 0;
        if ((outUv - hEx) * hDir > 0) {
            hEx = outUv;
        } else if ((hEx - outUv) * hDir > kHysDbUv) {
            const int64_t hdt = hEx - hT;
            hq0 += hDir * ((hdt * hdt) >> 20);
            hT   = hEx;
            hDir = -hDir;
            hEx  = outUv;
        }
        {   /* the fade: the turning point moves towards OUT+, q stays where it is */
            const int64_t d0 = hEx - hT;
            const uint32_t fq = (dtUs < 100000u ? dtUs : 100000u) * kHysFadeQ32;
            hT += (int32_t)((d0 * (int64_t)fq) >> 32);
            const int64_t d1 = hEx - hT;
            hq0 += hDir * (((d0 * d0) >> 20) - ((d1 * d1) >> 20));
        }
        const int64_t hd = hEx - hT;
        const int64_t hq = hq0 + hDir * ((hd * hd) >> 20);
        const int32_t *const lw = g_hys != 0u ? g_linWh : g_linW;
        for (uint8_t k = 0u; k < kLin; k++) {
            uint32_t sub = dtUs, n = 1u;
            while (sub > kLinTauUs[k] / 4u && n < 16u) {
                sub >>= 1;
                n <<= 1;
            }
            if (sub > kLinTauUs[k] / 4u) {
                lv[k] = xl;
                hv[k] = hq;
            } else {
                const uint32_t a = kLinPerUs[k] * sub;
                const uint32_t f = a - (uint32_t)(((uint64_t)a * a) >> 33);
                for (; n != 0u; n--) {
                    lv[k] += (int32_t)(((int64_t)(xl - lv[k]) * (int64_t)f) >> 32);
                    hv[k] += ((hq - hv[k]) * (int64_t)f) >> 32;   /* under 2.2e8 behind: fits */
                }
            }
            acc  += (int64_t)((xl - lv[k]) >> 6) * lw[k];   /* uV x nA/V: 1.5e7 x 1e7 x 9 fits */
            acch += (hq - hv[k]) * g_hysW[k];               /* uV^2 / 2^20 x nA/V^2 */
        }
        lin = source ? (int32_t)((acc * 4295) >> 32) : 0;   /* / 1e6 */
        hys = (source && g_hys != 0u) ? (int32_t)((acch * 4504) >> 32) : 0;   /* x 2^20 / 1e12 */
        if (g_lin != 0u) {
            na = slow + lin + hys;
        }
        if (g_creep != 0u) {
            na = creep;
        }
    }

    /* Start: at rest at the voltage found. A restart does not empty the capacitor. */
    PA_COLD_OWN("cap.rest") void rest(int32_t outUv)
    {
        const int32_t xs = curve(outUv);
        const int32_t lp = lowPart(outUv);
        for (uint8_t k = 0u; k < kN; k++) {
            v[k] = xs + (int32_t)(((int64_t)lp * (g_lowQ8[k] - 256)) >> 8);
        }
        for (int32_t &x : vt) {
            x = xs;
        }
        lastUv = lastVc = vf = lastVf = outUv;
        vfOk   = true;
        cr.rest(outUv);
        for (int32_t &x : lv) {
            x = outUv * 64;
        }
        for (int64_t &x : hv) {
            x = 0;
        }
        hq0  = 0;
        hT   = hEx = outUv;
        hDir = 1;
        hys  = 0;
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
inline constexpr uint32_t kSlackUs[kSlack] = {12000u, 60000u, 900000u};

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
    int32_t  hold;              /* the DUT's current before the step: stands while the band is open */
    int32_t  na;
    int32_t  lastCap;
    int32_t  slack[kSlack];
    uint32_t n;                 /* steps outside the band */
    uint32_t after;
    uint32_t jumpUs;            /* near 3.29 V: time left until the INA's side is read */
    int32_t  recent;            /* the last clean readings, 16 ms */
    int32_t  ref;               /* ... when the step began, and OUT+ then, mV */
    uint32_t refMv;
    uint32_t prevMv;            /* OUT+ of the last step, mV */
    bool     was;               /* the setpoint was moving */
    int64_t  calmQ;             /* what was shown, over 2 s, nA x 4096 */
    int64_t  ratQ;              /* the reading's drift from the held value as a share of the band, x 2^24: the soak fades fast,
                                 * its share of the band slowly, so the share is what the mean is taken of */
    int32_t  soak;              /* the band now, nA: 0 = shut */
    int32_t  lastQ;             /* the reading less the model, one step back */
    int32_t  jitQ8;             /* how far two such readings in a row differ, nA x 256, over 0.26 s */
    bool     fine;              /* the band is down in the noise: the drift is taken off, not each reading */
    bool     held;              /* the band has its value to hold on to */
    bool     deep;              /* OUT+ went under kDeepMv on this move: the soak back up is larger than the curve */

    int32_t calmNa() const { return (int32_t)(calmQ >> 12); }
    int32_t jit() const { return jitQ8 >> 8; }
    int32_t drift() const { return (int32_t)((ratQ * soak) >> 24); }

    /* The share of the gross soak current nothing can be told inside. */
    static int32_t share(const Model &m, bool deep)
    {
        int32_t b = 0;
        for (uint8_t i = 0u; i < 2u; i++) {
            const int32_t v  = i == 0u ? m.up : m.down;
            const int32_t g  = v > (1 << 20) ? (1 << 20) : (v < 0 ? 0 : v);   /* 1 mA: far over any soak */
            const int32_t set = deep && g_soakPm[i] != 0 && g_soakPm[i] < kSoakDeepPm ? kSoakDeepPm : g_soakPm[i];
            const int32_t pm  = set < 0 ? 0 : (set > 1000 ? 1000 : set);
            b += g / 1000 * pm + g % 1000 * pm / 1000;
        }
        return b;
    }

    /* The DUT's current now, for the band to hold on to. 16 ms alone carry the noise of single readings, and the band
     * holds that for minutes: the calm mean when the two agree within the noise. */
    void anchor()
    {
        const int32_t calm = calmNa();
        int32_t now = mag(recent - calm) <= kCalmNa + jit() ? calm : recent;
        /* the band of the step before is still open: what was shown differs from the held value by soak that is on its
         * way out, not by the DUT. Taken as the new value it stepped the level up 30 to 60 nA at every visit to 0 V
         * [V] 26.238, zreplay-9, -15. A change larger than the band is the DUT's and is taken */
        /* ... and up to the bands a drift is followed over: at the first rest after 11 s of movement the capacitor gave back
         * +228 to +245 nA, over the band, and the next move held +137 to +174 nA as a load for the rest of the sweep [V] 26.255 */
        if (held && soak != 0 && mag(now - ref) <= kOutBands * (soak < (1 << 24) ? soak : (1 << 24))) {
            now = ref;
        }
        ref  = now;
        hold = ref;
        held = true;
        /* the ratio belongs to the band and the held value before: both are new. Kept, it met a band of tens of uA at the
         * first reading after a fall (LOW at its floor past the tail): +0.9 uA in one 0.1 s reading [V] 26.213 */
        ratQ = 0;
    }

    /* q less its drift from the held value, inside the band b. */
    int32_t soaked(int32_t q, int32_t b, uint32_t dtUs)
    {
        if (b < kSoakQuietNa) {
            soak = 0;
            ratQ = 0;
            held = false;
            return q;
        }
        soak = b;
        uint32_t       sh = kDriftMin;
        const uint64_t bb = (uint64_t)(uint32_t)b * (uint32_t)b, jj = (uint64_t)(uint32_t)jit() * (uint32_t)jit();
        while (sh < kDriftMax && (bb << (sh - 11u)) < jj) {
            sh++;
        }
        const int32_t lim = kOutBands * (b < (1 << 24) ? b : (1 << 24));
        int32_t       e = q - hold, w = b;
        e = e > lim ? lim : (e < -lim ? -lim : e);
        while (w >= 32768) {   /* e x 4096 has to fit 32 bits */
            w /= 2;
            e /= 2;
        }
        const int32_t part = e * 4096 / w;
        ratQ += ((((int64_t)part << 12) - ratQ) * (int64_t)(dtUs < (1u << sh) ? dtUs : (1u << sh))) >> sh;
        const int64_t  dv = (ratQ * b) >> 24;
        const uint32_t d  = (uint32_t)(dv < 0 ? -dv : dv);
        if (d <= (uint32_t)b) {
            return q - (int32_t)dv;
        }
        uint32_t off;
        if (b < 46341) {   /* b^2 fits 32 bits */
            off = (uint32_t)b * (uint32_t)b / d;
        } else {
            const uint32_t r = ((uint32_t)b << 4) / ((d >> 4) + 1u);   /* b / d x 256 */
            off = ((uint32_t)b >> 8) * r + ((((uint32_t)b & 255u) * r) >> 8);
        }
        return dv < 0 ? q + (int32_t)off : q - (int32_t)off;
    }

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
        run(iNa, have, low, mixed, moving, m, b, dtUs);
        calmQ += (((int64_t)na * 4096 - calmQ) * (int64_t)(dtUs < (1u << kCalmShift) ? dtUs : (1u << kCalmShift))) >> kCalmShift;
    }

    void run(int32_t iNa, bool have, bool low, bool mixed, bool moving, const Model &m, const Band &b, uint32_t dtUs)
    {
        const bool    ramp = m.tailUs != 0u;
        const int32_t old = mag(lastCap), is = mag(m.na), acc = mag(m.na - lastCap);
        lastCap = m.na;
        const uint32_t mv = (uint32_t)(m.lastUv > 0 ? m.lastUv : 0) / 1000u;
        if (moving && !was) {   /* OUT+ of the step before: in this one it may already have moved */
            anchor();
            refMv = prevMv != 0u ? prevMv : mv;
        }
        was    = moving;
        prevMv = mv;
        const bool clip = have && low && (iNa <= b.floorNa + 1500 || (ramp && hold + m.na - acc < b.floorNa));
        if (clip && m.moveUv != 0) {   /* only while LOW cannot read: a reading is never overridden */
            follow(mv);
        }
        /* the 47 uF's own charge current pushed the range above LOW: mA taken off to nA cannot be read, a jump up from
         * 0 V showed +60 to +100 uA for one reading [V] zreplay-2 and -3. A DUT load in MID with a small step is still read */
        /* ... and the first step of a move, before the tail has begun: the model's charge current of that step (9.5 mA)
         * was shown whole, -95 uA in one 0.1 s reading on steps up from rest at 4.8 V [V] 26.235, 26.245, zreplay-28 */
        /* ... and in LOW on a ramp when the model's charge current is more than LOW can read at all: the two are not of the
         * same step. -110 uA and -36 uA in one reading at 4.9 and 4.6 V on the way 2.45 -> 5.09 V [V] 26.247, zreplay-42, -21 */
        const bool pushed = have && (is > kPushNa || old > kPushNa) && (!low || !ramp || is > kLowTopNa || old > kLowTopNa);
        after = clip || pushed ? b.recover : (after != 0u ? after - 1u : 0u);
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
        /* near 3.29 V the INA's bias jumps 45 uA and its side is only known once OUT+ stands still: a setpoint resting
         * 0.1 s in the band read +30 uA, and the tracker then held +1.4 uA as a load for the whole sweep [V] 26.228 */
        if (mv > kJumpLoMv && mv < kJumpHiMv) {   /* resting there the ramp ends before the side is read: -10 uA shown, and the
                                                    * next step held it as the DUT's current [V] zsweep-2 */
            jumpUs = ramp || m.moveUv != 0 ? kJumpHoldUs : (jumpUs > dtUs ? jumpUs - dtUs : 0u);
        } else {
            jumpUs = jumpUs > kJumpTailUs ? kJumpTailUs : jumpUs;
            jumpUs = jumpUs > dtUs ? jumpUs - dtUs : 0u;
        }
        const bool jump = jumpUs != 0u;
        if (!have || clip || pushed || jump || (ramp && (after != 0u || mixed))) {
            na     = hold;
            lastNa = have && !clip ? iNa : hold + m.na;   /* what went through the shunt */
            return;
        }
        const int32_t mean = ramp ? iNa / 2 + lastNa / 2 : iNa;   /* the same centre as a difference of two OUT+ means */
        lastNa = iNa;
        const int32_t q = mean - m.na;
        if (!ramp) {   /* one reading far off (a load step) counts as a few times the usual */
            const int32_t j = mag(q - lastQ), top = 4 * jit() + 100;
            jitQ8 += ((j < top ? j : top) * 256 - jitQ8) / 256;
        }
        lastQ = q;
        /* the band: the step allowance and the share of the soak */
        if (mv < kDeepMv) {
            deep = true;
        }
        const int32_t open = (allow >= b.quietNa ? allow : 0) + share(m, deep);
        if (open < kSoakQuietNa && mv >= kDeepMv) {   /* the band shut above 0 V: the capacitor has soaked back */
            deep = false;
        }
        if (open >= kSoakQuietNa && !held) {   /* it opens with no step of the setpoint: OUT+ moved by itself */
            anchor();
        }
        const int32_t qs = soaked(q, open, dtUs);   /* the drift is followed from the first reading on */
        /* the drift near the band's edge: single readings would cross it, their mean does not */
        const int32_t room = open - mag(drift());
        if (open >= (kLawJit + 1) * jit() && room >= 2 * jit()) {
            fine = false;
        } else if (open < kLawJit * jit() || room < jit()) {
            fine = true;
        }
        if (!ramp && (soak == 0 || fine)) {
            na = qs;
            recent += (na - recent) / 16;   /* what is shown: the next step holds on to it */
            if (soak == 0) {
                hold = recent;   /* the band open: the value from before the step stands */
            }
            n = 0u;
            return;
        }
        /* OUT+ standing still in the tail of a ramp: its noise times the 47 uF is in the model and not in the reading */
        const int32_t band = open + (ramp ? b.na + (is > old ? is : old) / 1000 * b.pm + acc / 1000 * b.accPm + (m.moveUv == 0 ? mag(m.chg) : 0) : 0);
        const int32_t e = q - hold, d = mag(e);
        n = d <= band ? 0u : n + 1u;
        if (n == 0u || (ramp && n < 2u)) {   /* a load change lasts 2 ms: one step alone is the ramp's own jerk [V] 26.130 */
            na = hold;
        } else {
            const int32_t r   = (int32_t)(((uint32_t)band << 4) / ((uint32_t)(d >> 4) + 1u));   /* band / d x 256, band under 2^28 */
            const int32_t off = (band >> 8) * r + (((band & 255) * r) >> 8);
            na = hold + (e < 0 ? -(d - off) : d - off);
            if (ramp && d > 8 * band && m.moveUv == 0) {   /* a load far over it, OUT+ standing still: the new level to hold */
                hold = ref = recent = q;
                refMv = mv;
                ratQ  = 0;
            }
        }
        if (!ramp) {
            recent += (na - recent) / 16;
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
