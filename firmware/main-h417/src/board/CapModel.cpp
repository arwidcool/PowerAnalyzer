/*
 * board/CapModel.cpp - see CapModel.h.
 */
#include "Ovp.h"
#include "board/CapModel.h"

#include "board/Cal.h"
#include "board/CapLogic.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board_config.h"
#include "fixmath.h"
#include "pa_age.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "pa_cold.h"

namespace {

CapLogic::Model s_c;
CapLogic::Clean s_d;
uint32_t        s_us;      /* last step */
int64_t         s_dut;     /* the DUT's charge, fC */
uint32_t        s_ramp;    /* steps while charging */
int32_t         s_lastNa;  /* 'cal terms': the last step's current, zero taken off */
bool            s_busy;    /* the last step was inside a ramp or its allowance */
uint8_t         s_top;     /* coarsest range in the step before */
uint32_t        s_stillUs; /* since the last move or ramp */
int32_t         s_fromUv;  /* OUT+ where the last move started */
bool            s_rested;  /* the model started at the voltage found */
uint8_t         s_fromHigh; /* steps left of a range's settling after HIGH */
uint32_t        s_holdUs = CFG_ZLIVE_HOLD_US;   /* still this long before the zero learns: grows with the move */
bool            s_moved;
int32_t         s_uzBlk[CFG_UZ_BLOCKS];   /* manual zero: sums of the last blocks of what is left (reading less model) */
int32_t         s_uzAcc;    /* the block being filled */
uint8_t         s_uzAccN;
uint8_t         s_uzI;      /* next block to write */
uint8_t         s_uzK;      /* full blocks held */
uint8_t         s_uzTop;
bool            s_uzPend;   /* clicked with no full block yet (just after a move): applied with the first one */

/* the mean of the blocks held goes into the live zero; the blocks then read 0 */
PA_COLD void uzApply()
{
    int32_t tot = 0;
    for (uint8_t k = 0u; k < s_uzK; k++) {
        tot += s_uzBlk[k];
    }
    const int32_t mean = tot / (int32_t)((uint32_t)s_uzK << CFG_UZ_BLOCK_SHIFT);
    Cal::zeroAdd(s_uzTop, mean);
    for (uint8_t k = 0u; k < s_uzK; k++) {
        s_uzBlk[k] -= mean << CFG_UZ_BLOCK_SHIFT;
    }
    s_uzAcc -= mean * (int32_t)s_uzAccN;
    s_uzPend = false;
}

/* Mean of a channel, nanovolts at the pin. */
uint32_t meanNv(const Acq::Sum &s)
{
    const uint32_t q8 = ((s.sum / s.n) << 8) + ((s.sum % s.n) << 8) / s.n;   /* code with 8 more bits */
    return (uint32_t)(((uint64_t)q8 * (CFG_VREF_UV * 1000ull)) >> 24);
}

}  // namespace

uint32_t CapModel::outUv(const Acq::Sum &s)
{
    const int32_t  pin = Cal::ldoUv((int32_t)(meanNv(s) / 1000u));
    const uint32_t p   = pin < 0 ? 0u : (uint32_t)pin;
    /* pin x 1000000 / ppm, by long division in 32 bits */
    const uint32_t r = (p % CFG_DIV_LDO_VOLT_PPM) * 1000u;
    return p / CFG_DIV_LDO_VOLT_PPM * 1000000u + r / CFG_DIV_LDO_VOLT_PPM * 1000u +
           r % CFG_DIV_LDO_VOLT_PPM * 1000u / CFG_DIV_LDO_VOLT_PPM;
}

int32_t CapModel::currentNa(const Acq::Sum (&s)[4], uint32_t uvOut, bool &floor)
{
    static const uint32_t kDiv[3] = {CFG_SHUNT_200R_NV_PER_UA / 1000u, CFG_SHUNT_2R_NV_PER_UA / 1000u, CFG_SHUNT_20MR_NV_PER_UA};
    const uint32_t total = s[0].n + s[1].n + s[2].n;
    int64_t        na    = 0;
    floor                = false;
    for (uint8_t i = 0; i < 3u; i++) {
        if (s[i].n == 0u) {
            continue;
        }
        const int64_t  d   = (int64_t)meanNv(s[i]) - (int64_t)(CFG_INA_REF_UV * 1000u);
        const uint32_t mag = (uint32_t)(d < 0 ? -d : d) / kDiv[i];   /* nA in low and mid, uA in high */
        floor = floor || (i == 0u && d < 0 && mag > CFG_CAP_FLOOR_NA);
        const int32_t  c   = Cal::currentUv((Cal::Rng)i, d < 0 ? -(int32_t)mag : (int32_t)mag, uvOut);
        const int64_t  v   = i == 2u ? (int64_t)c * 1000 : (int64_t)c;
        const uint32_t w   = ((s[i].n << 12) + total / 2u) / total;   /* share x 4096 */
        na += w == 4096u ? v : (v * (int64_t)w) >> 12;
    }
    return na > INT32_MAX ? INT32_MAX : (na < INT32_MIN ? INT32_MIN : (int32_t)na);
}

/* One step per CFG_CAP_STEP_US, over every sample since the last: the fastest branch takes 20 ms, and the mean keeps the
 * noise of single samples out. */
void CapModel::task()
{
    const uint32_t dt = usSince(s_us);
    if (dt < CFG_CAP_STEP_US) {
        return;
    }
    s_us += dt;
    Acq::Sum s[4];
    Acq::takeStep(s);
    if (s[3].n == 0u || dt > 50000u) {   /* no stream, or longer than the sums hold */
        return;   /* the next step covers the gap */
    }
    const uint32_t uv   = outUv(s[3]);
    const bool     have = s[0].n + s[1].n + s[2].n != 0u;
    bool           floor = false;
    const int32_t  na   = have ? currentNa(s, uv, floor) : 0;
    s_lastNa = na;
    const bool     low  = s[0].n != 0u && s[1].n + s[2].n == 0u;
    uint32_t shuntMv = 0u;   /* the INA sits on the LDO side: with K1 open the posts read about 0 [V] 26.134 */
    if (Ovp::outMv(shuntMv, CFG_IOUT_MAX_AGE_MS)) {
        Cal::zlJumpSee(na, shuntMv * 1000u, low);
    }
    const int16_t *nf = Cal::capNf();
    if (nf == nullptr) {
        Cal::zeroStep(na, low, uv, true);
        return;
    }
    const bool source = SourceEnable::cosOn(), moving = source && Setpoints::moving();
    if (!s_rested) {
        s_c.rest((int32_t)uv);
        s_rested = true;
    }
    s_c.step(nf, (int32_t)uv, dt, source, moving, moving ? CFG_CAP_MOVE_UV : CFG_CAP_STILL_UV, CFG_CAP_TAIL_US, CFG_CAP_LAG_US);
    /* Output off: what the capacitor still gives back flows through the shunt too, -418 nA at 2 s and -89 nA at 18 s after
     * a 15 V walk [V] 26.192. The zero is taken without it, and not at all while it is large. */
    Cal::zeroStep(na - s_c.back, low, uv, s_c.back < CFG_CAL_AZ_BACK_NA && s_c.back > -CFG_CAL_AZ_BACK_NA);
    static const int32_t kBand[3] = {CFG_CAP_BAND_NA, CFG_CAP_BAND_MID_NA, CFG_CAP_BAND_HIGH_NA};
    const uint8_t        top      = s[2].n != 0u ? 2u : s[1].n != 0u ? 1u : 0u;
    const bool           mixed    = (s[0].n != 0u) + (s[1].n != 0u) + (s[2].n != 0u) > 1;
    /* HIGH because the 47 uF charges (a step of 6 V and more): the reading there is mA off the model, and a 10 V step
     * left -52 uA in the 0.1 s reading that held its ramp [V] 26.212. Held, like a step of two ranges. */
    const bool           charge   = top == 2u && (s_c.na > CFG_CAP_HIGH_CHARGE_NA || s_c.na < -CFG_CAP_HIGH_CHARGE_NA);
    /* ... and so are the first steps of the range below it: its first reading after HIGH was mA under the model, and one
     * 10 V step in three still left -2.9 uA [V] 26.214. Only in a ramp: the step tracker holds nothing outside one. */
    const bool           settle   = top != 2u && s_fromHigh != 0u;
    s_fromHigh                    = top == 2u ? (uint8_t)CFG_CAP_RECOVER : (uint8_t)(s_fromHigh != 0u ? s_fromHigh - 1u : 0u);
    if (!source) {   /* LDO off: nothing can reach the DUT, so its current is 0 and the next switch-on starts from 0. Stepped
                      * on what the capacitor gives back, the tracker took that as the DUT's current before the step [V] 26.252 */
        const int32_t jit = s_d.jitQ8;   /* the noise of the readings stays known */
        s_d       = {};
        s_d.jitQ8 = jit;
    } else {
        s_d.step(na, have, low, mixed || charge || settle, moving, s_c,
                 {kBand[top > s_top ? top : s_top], CFG_CAP_BAND_PM, CFG_CAP_BAND_ACC_PM, {CFG_CAP_SLACK_NA_V}, CFG_CAP_ARM_NA,
                  Cal::currentUv(Cal::Rng::Low, -CFG_CAP_FLOOR_NA, uv), CFG_CAP_QUIET_NA, CFG_CAP_RECOVER}, dt);
    }
    s_top = top;
    s_dut += (int64_t)s_d.na * dt;
    int32_t allow = 0;
    for (const int32_t v : s_d.slack) {
        allow += v;
    }
    /* the soak band open: the reading is the step tracker's, less the drift inside the band */
    s_busy = s_c.tailUs != 0u || allow >= CFG_CAP_QUIET_NA || s_d.soak != 0 || (!source && uv > CFG_CAP_EMPTY_UV);
    s_ramp += s_busy ? 1u : 0u;
    /* still: no move and the model's step tail is over (the soak itself is in the model, so busy does not stop it) */
    /* output off is not still: counted on while off, the zero learned from the first step after switch-on, before K1
     * closed, and 80 such steps left +1005 nA in it (every reading -0.9 to -1.0 uA) [V] 26.244 */
    s_stillUs = !source || moving || s_c.tailUs != 0u ? 0u : (s_stillUs > 0xF0000000u ? s_stillUs : s_stillUs + dt);
    /* the soak left after a step scales with its size: 0.5 V leaves about 1 nA at 7 s, 12 V up to 50 nA at 20-45 s [V] raw-8 */
    if (!source) {
        s_fromUv = (int32_t)uv;
        s_moved  = false;
    } else if (s_stillUs == 0u) {
        s_moved = true;
    } else if (s_moved) {
        const uint32_t mv = (uint32_t)((int32_t)uv > s_fromUv ? (int32_t)uv - s_fromUv : s_fromUv - (int32_t)uv) / 1000u;
        const uint32_t h  = CFG_ZLIVE_HOLD_MIN_US + (mv < 15000u ? mv : 15000u) * CFG_ZLIVE_HOLD_US_PER_MV;
        s_holdUs = h < CFG_ZLIVE_HOLD_US ? h : CFG_ZLIVE_HOLD_US;
        s_fromUv = (int32_t)uv;
        s_moved  = false;
    }
    /* manual zero ('cal uz', the page's Zero button): a running mean of what is left, kept while OUT+ stands still in one
     * range, relay open or closed; a click puts it into the live zero at once */
    if (top != s_uzTop || s_stillUs == 0u) {
        s_uzTop  = top;
        s_uzK    = 0u;
        s_uzI    = 0u;
        s_uzAcc  = 0;
        s_uzAccN = 0u;
    } else if (have && !mixed) {
        const int32_t e = na - s_c.na;
        s_uzAcc += e > CFG_UZ_CLIP_NA ? CFG_UZ_CLIP_NA : (e < -CFG_UZ_CLIP_NA ? -CFG_UZ_CLIP_NA : e);
        if (++s_uzAccN == (1u << CFG_UZ_BLOCK_SHIFT)) {
            s_uzBlk[s_uzI] = s_uzAcc;
            s_uzI          = (uint8_t)((s_uzI + 1u) & (CFG_UZ_BLOCKS - 1u));
            s_uzK          = s_uzK < CFG_UZ_BLOCKS ? (uint8_t)(s_uzK + 1u) : s_uzK;
            s_uzAcc        = 0;
            s_uzAccN       = 0u;
            if (s_uzPend) {
                uzApply();
            }
        }
    }
    /* K1 open: nothing reaches the posts, so what is left after the tables and the model is the board's own draw */
    if (source && have && !mixed && !Relay::k1Closed() && !s_moved && s_stillUs >= s_holdUs && g_learn != 0u) {
        Cal::zeroLearn(top, na - s_c.na, uv / 1000u);
    }
}

PA_COLD void CapModel::userZero()
{
    if (s_uzK != 0u) {
        uzApply();
    } else {
        s_uzPend = true;
    }
}

PA_COLD void CapModel::show()
{
    int32_t allow = 0;
    for (const int32_t v : s_d.slack) {
        allow += v;
    }
    Debug::printf("  cap: na %ld  model %ld  dut %ld  allow %ld  busy %u  still %lu ms  hold %lu ms  out %ld uV  k1 %u  back %ld", (long)s_lastNa,
                  (long)s_c.na, (long)s_d.na, (long)allow, (unsigned)s_busy, (unsigned long)(s_stillUs / 1000u), (unsigned long)(s_holdUs / 1000u), (long)s_c.lastUv,
                  (unsigned)Relay::k1Closed(), (long)s_c.back);
    Debug::printf("  soak up %ld down %ld  band %ld  drift %ld  held %ld  jitter %ld%s\r\n", (long)s_c.up, (long)s_c.down, (long)s_d.soak, (long)s_d.drift(),
                  (long)s_d.hold, (long)s_d.jit(), s_d.fine ? "  fine" : "");
}

bool CapModel::outUvNow(uint32_t &uv)
{
    if (s_us == 0u || usSince(s_us) > CFG_CAP_OUT_AGE_US || s_c.lastUv <= 0) {
        return false;
    }
    uv = (uint32_t)s_c.lastUv;
    return true;
}

void CapModel::mark(Mark &m) { m = {s_c.q, s_dut, s_us, s_ramp}; }

namespace {
/* Relay open: nothing reaches the posts, so the true current is 0; everything the shunt sees is the board's own draw,
 * which is compensated and never shown (owner 12-17). It is learned meanwhile (Cal::zeroLearn) for when K1 closes. */
bool dead() { return !Relay::k1Closed() && CapModel::g_showDead == 0u; }
}  // namespace

int32_t CapModel::clean(const Mark &m, int32_t na, bool floor)
{
    if (dead()) {
        return 0;
    }
    if (Cal::capNf() == nullptr) {
        return na;
    }
    const uint32_t d = s_us - m.us;
    if (m.ramp == s_ramp && !s_busy) {   /* standing still: the aperture to the sample, less the soaking */
        return CapLogic::clean(na, d == 0u ? s_c.na : CapLogic::Model::meanNa(s_c.q - m.q, d), floor);
    }
    return d == 0u ? s_d.na : CapLogic::Model::meanNa(s_dut - m.dut, d);
}

int32_t CapModel::cleanNow(int32_t na, bool floor)
{
    if (dead()) {
        return 0;
    }
    if (Cal::capNf() == nullptr) {
        return na;
    }
    return s_busy ? s_d.na : CapLogic::clean(na, s_c.na, floor);
}
