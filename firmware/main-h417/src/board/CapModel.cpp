/*
 * board/CapModel.cpp - see CapModel.h.
 */
#include <string.h>

#include "Ovp.h"
#include "board/CapModel.h"

#include "board/Cal.h"
#include "board/CapLogic.h"
#include "board/ChargePump.h"
#include "board/Relay.h"
#include "board/Retain.h"
#include "board/ScpiBoard.h"
#include "board/Sense.h"
#include "board/Setpoints.h"
#include "board/Settings.h"
#include "board/SourceEnable.h"
#include "board/CalGuide.h"
#include "board/CurCal.h"
#include "board/ZeroAll.h"
#include "board/OutputSeq.h"
#include "board/ZeroSweep.h"
#include "board_config.h"
#include "div64.h"
#include "fixmath.h"
#include "pa_age.h"
#include "shared_mailbox.hpp"
#include "shared_ui.hpp"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "pa_cold.h"

namespace {

CapLogic::Model s_c;
CapRead::Reader s_rd;
uint32_t        s_cmdUs = CFG_CAP_CMD_US;   /* since the last setpoint move or switch-on */
int32_t         s_uvOld[8];   /* OUT+ of the last steps */
uint32_t        s_uvN;
bool            s_bad;     /* the last step was inside a setpoint move, or on the floor after one */
bool            s_wasOn;
uint32_t        s_us;      /* last step */
uint32_t        s_gapUs;   /* without samples since the last step */
int32_t         s_lastNa;  /* 'cal terms': the last step's current, zero taken off */
uint32_t        s_stillUs; /* since the last move or ramp */
int32_t         s_fromUv;  /* OUT+ where the last move started */
bool            s_rested;  /* the model started at the voltage found */
uint32_t        s_holdUs = CFG_ZLIVE_HOLD_US;   /* still this long before the zero learns: grows with the move */
bool            s_moved;
int32_t         s_uzBlk[CFG_UZ_BLOCKS];   /* manual zero: means of the last blocks of what is left (reading less model), nA */
int64_t         s_uzAcc;    /* the block being filled */
uint8_t         s_uzAccN;
uint8_t         s_uzI;      /* next block to write */
uint8_t         s_uzK;      /* full blocks held */
uint8_t         s_uzTop;
StreamCorr::Ring s_sc;     /* per step: what the stream header adds */
uint32_t        s_scUv;     /* OUT+ of the last step */
int32_t         s_voltFix;  /* uV the calibration adds to OUT+ */
bool            s_uzPend;   /* clicked with no full block yet (just after a move): applied with the first one */

/* The mean of the newest blocks that are alike, so a load that changed within the 2 s counts from its change. K1 closed: it
 * is the reference. Open: it goes into the live zero, and the blocks then read 0. */
PA_COLD bool uzApply()
{
    static constexpr int32_t kAlike[3] = {300, 10000, 300000};   /* nA: over the noise of a block */
    s_uzPend = false;
    const int32_t now = s_uzBlk[(s_uzI - 1u) & (CFG_UZ_BLOCKS - 1u)];
    int32_t       off = 0;   /* sum over now: fits, 16 x 300 uA */
    uint8_t       n   = 0u;
    for (; n < s_uzK; n++) {
        const int64_t d = (int64_t)s_uzBlk[(s_uzI - 1u - n) & (CFG_UZ_BLOCKS - 1u)] - now;
        if (d > kAlike[s_uzTop] || d < -kAlike[s_uzTop]) {
            break;
        }
        off += (int32_t)d;
    }
    int32_t mean = now + off / (int32_t)n;
    if (Relay::k1Closed()) {
        if (mean >= CFG_UZ_MAX_NA || mean <= -CFG_UZ_MAX_NA) {
            return false;
        }
        const int32_t own = s_uzTop == 0u ? 0 : s_uzTop == 1u ? CFG_UZ_OWN_MID_NA : CFG_UZ_OWN_HIGH_NA;
        if (mean < own && mean > -own) {   /* this range's own error: the finer ranges do not have it */
            Cal::ownSet(s_uzTop, mean);
            for (uint8_t k = 0u; k < s_uzK; k++) {
                s_uzBlk[k] -= mean;
            }
            s_uzAcc -= (int64_t)mean * s_uzAccN;
        } else {
            Cal::refSet(mean);
        }
        return true;
    }
    mean = mean > CFG_UZ_CLIP_NA ? CFG_UZ_CLIP_NA : (mean < -CFG_UZ_CLIP_NA ? -CFG_UZ_CLIP_NA : mean);
    Cal::zeroAdd(s_uzTop, mean);
    for (uint8_t k = 0u; k < s_uzK; k++) {
        s_uzBlk[k] -= mean;
    }
    s_uzAcc -= (int64_t)mean * s_uzAccN;
    return true;
}

/* The capacitor's current in the last step. Output off: what it still gives back flows through the shunt too. */
inline int32_t capNow() { return !s_wasOn ? s_c.back : s_cmdUs >= CFG_CAP_CMD_US ? s_c.br : s_c.full; }

/* Mean of a channel, nanovolts at the pin. */
uint32_t meanNv(const Acq::Sum &s)
{
    const uint32_t half = (uint32_t)(s.sum >> 1);   /* 33 bits by 32: twice the half */
    uint32_t       q = half / s.n * 2u, r = half % s.n * 2u + ((uint32_t)s.sum & 1u);
    if (r >= s.n) {
        r -= s.n;
        q++;
    }
    const uint32_t q8 = (q << 8) + (r << 8) / s.n;   /* code with 8 more bits */
    return (uint32_t)(((uint64_t)q8 * (CFG_VREF_UV * 1000ull)) >> 24);
}

uint32_t postUv(int32_t pin)
{
    const uint32_t p = pin < 0 ? 0u : (uint32_t)pin;
    /* pin x 1000000 / ppm, by long division in 32 bits */
    const uint32_t r = (p % CFG_DIV_LDO_VOLT_PPM) * 1000u;
    return p / CFG_DIV_LDO_VOLT_PPM * 1000000u + r / CFG_DIV_LDO_VOLT_PPM * 1000u +
           r % CFG_DIV_LDO_VOLT_PPM * 1000u / CFG_DIV_LDO_VOLT_PPM;
}

}  // namespace

int32_t CapModel::gives() { return capNow(); }

uint32_t CapModel::outUv(const Acq::Sum &s) { return postUv(Cal::ldoUv((int32_t)(meanNv(s) / 1000u))); }

StreamCorr::Got CapModel::streamCorr(uint32_t first, uint32_t seq, uint32_t done, int32_t &corrNa, int32_t &g24, uint8_t &marks, StreamCorr::Ends &ends, int32_t &ref)
{
    const StreamCorr::Got g = s_sc.mean(first, done, corrNa, &marks, &ends);
    if (g == StreamCorr::Got::Wait || g == StreamCorr::Got::No) {
        return g;
    }
    const bool still = ends.loUv == ends.hiUv;
    ends.midLo  = Cal::streamTurn(StreamCorr::OffMidNa, (uint32_t)ends.loUv);
    ends.highLo = Cal::streamTurn(StreamCorr::OffHighUa, (uint32_t)ends.loUv) * 1000;
    ends.midHi  = still ? ends.midLo : Cal::streamTurn(StreamCorr::OffMidNa, (uint32_t)ends.hiUv);
    ends.highHi = still ? ends.highLo : Cal::streamTurn(StreamCorr::OffHighUa, (uint32_t)ends.hiUv) * 1000;
    const StreamCorr::Turn t = StreamCorr::turnOf(seq);
    if (t == StreamCorr::RefUa || ref == StreamCorr::kNone || !Relay::k1Closed()) {
        ref = Cal::refNa();
    }
    corrNa -= corrNa == StreamCorr::kNone ? 0 : ref;
    g24 = t == StreamCorr::RefMark ? StreamCorr::kRefMark : t == StreamCorr::RefUa ? ref / 1000 : t == StreamCorr::Volts ? s_voltFix : t == StreamCorr::CapNf ? StreamCorr::capNf(s_scUv) : Cal::streamTurn((uint8_t)t, s_scUv);
    return StreamCorr::fits24(g24) ? g : StreamCorr::Got::No;
}

int64_t CapModel::currentNaWide(const Acq::Sum (&s)[4], uint32_t uvOut, bool &floor)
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
    return na;
}

int32_t CapModel::currentNa(const Acq::Sum (&s)[4], uint32_t uvOut, bool &floor)
{
    const int64_t na = currentNaWide(s, uvOut, floor);
    return na > INT32_MAX ? INT32_MAX : (na < INT32_MIN ? INT32_MIN : (int32_t)na);
}

/* ---- the front panel's windows */
namespace {
struct Win {
    Acq::Sum       s[4];
    CapModel::Mark a, b;
    int64_t        ui;                    /* (uV above uv0) x nA / 1024 x us: the power a product of the means would miss */
    int64_t        iLo, iHi, pLo, pHi;    /* nA, fW */
    uint32_t       us, good, vLo, vHi, uv0;
} s_win, s_full;
int32_t s_winOff;
SharedUi *s_msTo;   /* the 1 ms steps go there too */
uint32_t  s_msAt;   /* the last one */
Acq::Ends s_ends[4];   /* the lowest and highest code of this step */
bool    s_fullOn;

void winStart()
{
    memset(&s_win, 0, sizeof(s_win));
    CapModel::mark(s_win.a);
}

uint32_t offUv(uint32_t uv) { return (int32_t)uv + s_winOff > 0 ? (uint32_t)((int32_t)uv + s_winOff) : 0u; }

/* This step for the graph: u, i its means as shown, wide the current before the capacitor and the zero came off. Its lowest and
 * highest single reading get the calibration of a mean, and the same taken off. */
void msPut(SharedUi &to, uint32_t u, int64_t i, uint32_t uv, int64_t wide)
{
    uint32_t vLo = u, vHi = u;
    int64_t  lo = i, hi = i;
    if (!Relay::k1Closed()) {   /* nothing of ours at the posts: as on Home */
        u = vLo = vHi = CapModel::postsUv();
        i = lo = hi = 0;
    } else {
        for (uint8_t e = 0u; e < 2u; e++) {
            for (uint8_t k = 0u; k < 4u; k++) {
                if (s_ends[k].lo > s_ends[k].hi || (k < 3u && i == CapModel::kNone)) {
                    continue;
                }
                Acq::Sum one[4] = {};
                one[k]          = {1u, e == 0u ? s_ends[k].lo : s_ends[k].hi};
                if (k == 3u) {
                    const uint32_t v = offUv(CapModel::outUv(one[3]));
                    vLo = v < vLo ? v : vLo;
                    vHi = v > vHi ? v : vHi;
                    continue;
                }
                bool          floor;
                const int64_t x = CapModel::currentNaWide(one, uv, floor) - wide + i;
                lo = x < lo ? x : lo;
                hi = x > hi ? x : hi;
            }
        }
    }
    const uint32_t k = to.msWr, now = millis(), t = now - s_msAt;
    const bool     none = i == CapModel::kNone, big = i > INT32_MAX;
    s_msAt = now;
    to.ms[k % UiShare::kMsRing] = {u / 4u | (none ? UiShare::kMsNone : big ? UiShare::kMsBig : 0u) |
                                       (t < 64u ? t : 1u) << UiShare::kMsShift,
                                   none ? 0 : big ? (int32_t)(uint32_t)((uint64_t)i >> 10) : (int32_t)i,
                                   UiShare::msVolt(vLo), UiShare::msVolt(vHi), UiShare::msKey(none ? 0 : lo), UiShare::msKey(none ? 0 : hi)};
    mboxFence();
    to.msWr = k + 1u;
}

/* After the model's step: cleanNow() is this step's. */
void winAdd(const Acq::Sum (&s)[4], uint32_t uv, int64_t wide, bool have, uint32_t dt)
{
    if (s_win.us + dt > 160000u) {   /* the loop was held over 60 ms: the sums hold no more */
        winStart();
        return;
    }
    if (s_win.us == 0u) {
        s_win.vLo = 0xFFFFFFFFu;
        s_win.iLo = s_win.pLo = INT64_MAX;
        s_win.iHi = s_win.pHi = INT64_MIN;
    } else {
        (void)CapModel::ready(s_win.a);   /* its sums are kept for 32 ms only */
    }
    for (uint8_t k = 0u; k < 4u; k++) {
        s_win.s[k].n += s[k].n;
        s_win.s[k].sum += s[k].sum;
    }
    const uint32_t u = offUv(uv);
    s_win.uv0 = s_win.us == 0u ? u : s_win.uv0;
    s_win.us += dt;
    s_win.vLo = u < s_win.vLo ? u : s_win.vLo;
    s_win.vHi = u > s_win.vHi ? u : s_win.vHi;
    const int64_t i = !have ? CapModel::kNone : CapModel::shownNow(wide);
    if (SharedUi *const to = s_msTo) {
        msPut(*to, u, i, uv, wide);
    }
    if (i != CapModel::kNone) {
        const int64_t p = (int64_t)u * i;
        s_win.ui += ((((int64_t)u - (int64_t)s_win.uv0) * i) >> 10) * (int64_t)dt;
        s_win.good += dt;
        s_win.iLo = i < s_win.iLo ? i : s_win.iLo;
        s_win.iHi = i > s_win.iHi ? i : s_win.iHi;
        s_win.pLo = p < s_win.pLo ? p : s_win.pLo;
        s_win.pHi = p > s_win.pHi ? p : s_win.pHi;
    }
    if (s_win.us >= CFG_UI_READ_MS * 1000u) {
        CapModel::mark(s_win.b);
        s_full   = s_win;
        s_fullOn = true;
        winStart();
    }
}

int64_t nwOf(int64_t fw) { return divSigned(divSigned(fw, 1000u), 1000u); }
int32_t s_devNa;   /* the current less our capacitor, over about 16 steps */

/* A start in the stream. Our own capacitor charges: marked, its values as measured. Behind the open relay otherwise: the posts have 0 V. */
uint32_t startMarks(bool back)
{
    const bool lift = OutputSeq::lifting(back), open = OutputSeq::behindRelay();
    return (lift ? StreamCorr::kStart : 0u) | (lift && open ? StreamCorr::kOpen : open || ZeroSweep::away() ? StreamCorr::kAway : 0u);
}

}  // namespace

void CapModel::stepsTo(SharedUi *ui) { s_msTo = ui; }
/* Nothing of ours (owner 12-27). In a discharge the posts' own voltage, with remote sense only: without its leads SENSE+ follows OUT+. */
uint32_t CapModel::postsUv()
{
    const int32_t mv = Sense::on() ? Relay::dischargeMv() : 0;
    return mv > 0 ? (uint32_t)mv * 1000u : 0u;
}
void CapModel::windowOff(int32_t uv) { s_winOff = uv; }

namespace {
/* The closed window's figures, 10 a second. takeWindow() asks more often. */
PA_COLD_SEC void windowOut(CapModel::Window &w)
{
    using namespace CapModel;
    bool floor;
    w.us   = s_full.us;
    w.uv   = outUv(s_full.s[3]);
    w.uvLo = s_full.vLo;
    w.uvHi = s_full.vHi;
    w.none = s_full.s[0].n + s_full.s[1].n + s_full.s[2].n == 0u;
    if (w.none) {
        return;
    }
    const int64_t wide = currentNaWide(s_full.s, w.uv, floor);
    w.na   = shown(s_full.a, s_full.b, wide);
    w.none = w.na == kNone;
    if (w.none) {
        return;
    }
    uint32_t us = s_full.good;
    int64_t  ui = s_full.ui;
    for (; us > 65535u; us >>= 1) {
        ui /= 2;
    }
    w.nw   = nwOf((int64_t)s_full.uv0 * w.na + (us != 0u ? divSigned(ui, us) * 1024 : 0));
    w.naLo = s_full.iLo < w.na ? s_full.iLo : w.na;
    w.naHi = s_full.iHi > w.na ? s_full.iHi : w.na;
    w.nwLo = w.nwHi = w.nw;
    if (us != 0u) {
        const int64_t lo = nwOf(s_full.pLo), hi = nwOf(s_full.pHi);
        w.nwLo = lo < w.nw ? lo : w.nw;
        w.nwHi = hi > w.nw ? hi : w.nw;
    }
}
}  // namespace

bool CapModel::takeWindow(Window &w)
{
    if (!s_fullOn || !(ready(s_full.a) & ready(s_full.b))) {
        return false;
    }
    s_fullOn = false;
    windowOut(w);
    return true;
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
    Acq::takeStep(s, s_ends);
    if (s[3].n == 0u || dt > 50000u) {   /* no stream, or longer than the sums hold */
        s_gapUs += dt < 0xFFFFFFFFu - s_gapUs ? dt : 0xFFFFFFFFu - s_gapUs;
        return;
    }
    const uint32_t uv   = outUv(s[3]);
    const bool     have = s[0].n + s[1].n + s[2].n != 0u;
    bool           floor = false;
    const int64_t  wide = have ? currentNaWide(s, uv, floor) : 0;
    const int32_t  na   = wide > INT32_MAX ? INT32_MAX : (wide < INT32_MIN ? INT32_MIN : (int32_t)wide);
    s_lastNa = na;
    const int32_t  base = Cal::streamBaseNa(uv);   /* before zlJumpSee: the zero this step's own reading had */
    const uint32_t end  = Acq::doneTo();
    s_scUv    = uv;
    Sense::feed((int32_t)(wide >> 10));
    ScpiBoard::learnUv(uv);
    s_voltFix = (int32_t)uv + ScpiBoard::addUv(uv) - (int32_t)postUv((int32_t)(meanNv(s[3]) / 1000u));
    const bool     low  = s[0].n != 0u && s[1].n + s[2].n == 0u;
    uint32_t shuntMv = 0u;   /* the INA sits on the LDO side: with K1 open the posts read about 0 [V] 26.134 */
    if (Ovp::outMv(shuntMv, CFG_IOUT_MAX_AGE_MS)) {
        Cal::zlJumpSee(na, shuntMv * 1000u, low);
    }
    const int16_t *nf = Cal::capNf();
    if (nf == nullptr) {
        s_sc.put(end, base, false, false, (int32_t)uv);
        Cal::zeroStep(na, low, uv, true);
        winAdd(s, uv, wide, have, dt);
        return;
    }
    /* after a switch-off with the relay still closed the capacitor runs back through the shunt all the same (12-27) */
    const bool falls = Relay::holding(), source = SourceEnable::cosOn() || falls, moving = falls || (source && Setpoints::moving());
    if (!s_rested) {
        s_c.rest((int32_t)uv);
        Retain::creepBack(s_c.cr);   /* what the capacitor still held before a reset it holds after it */
        s_rested = true;
    }
    if (s_gapUs != 0u) {   /* the capacitor went on soaking while nothing was read: at the voltage found now */
        s_c.cr.step((int32_t)uv, s_gapUs);
        s_gapUs = 0u;
    }
    s_c.step(nf, (int32_t)uv, dt, source, moving, moving ? CFG_CAP_MOVE_UV : CFG_CAP_STILL_UV, CFG_CAP_TAIL_US, CFG_CAP_LAG_US);
    Retain::creepKeep(s_c.cr);
    /* the setpoint moves, or did within the second: only then a step can be the charge of the 47 uF instead of the DUT */
    s_cmdUs = moving || source != s_wasOn ? 0u : (s_cmdUs > 0xF0000000u ? s_cmdUs : s_cmdUs + dt);
    s_wasOn = source;
    /* in CC the load moves OUT+: counted as our move, 2 A were given as no reading [V] 26.728 */
    const bool    cmd = s_cmdUs < CFG_CAP_CMD_US && !Setpoints::ccHolds();
    const int32_t was = s_uvOld[(s_uvN - CapRead::kBack) & 7u], up = (int32_t)uv - was;
    s_uvOld[s_uvN++ & 7u] = (int32_t)uv;
    /* The user's choice (SENS:CURR:HIDE, off by default): no reading this long after a change. Raw samples and tests see all. */
    const bool    hide = s_cmdUs < Settings::get().hide * 10000u;
    const bool    move = cmd && (up > CapRead::kMoveUv || up < -CapRead::kMoveUv);
    s_bad = hide || move || (cmd && floor);
    /* the stream: a move is sent too, marked. LOW at its lower end is in the raw codes: the PC gives those samples no value */
    /* The range the load alone needs, from its own current: a load that keeps the range up does not keep the mark */
    s_devNa = moving ? 0 : s_devNa + (int32_t)(((int64_t)na - s_c.full - s_devNa) / 16);   /* not while our own charge is far larger. Over 8 what was left of it passed for a load */
    const int32_t dev  = s_devNa < 0 ? -s_devNa : s_devNa;
    /* just after the ramp the last of the charge, 0.3 to 0.6 mA, passed for a load: the mark ended 7 to 19 ms before MID did [V] 26.1032 */
    const uint8_t used = s[2].n != 0u ? 2u : s[1].n != 0u ? 1u : 0u, need = s_cmdUs < CFG_OUTSEQ_NEED_US ? 0u : dev > CFG_OUTSEQ_NEED_HIGH_NA ? 2u : dev > CFG_OUTSEQ_NEED_MID_NA ? 1u : 0u;
    const ChargePump::Range ask = ChargePump::asked();
    const uint8_t fixed = ask == ChargePump::Range::High ? 2u : ask == ChargePump::Range::Mid ? 1u : 0u;
    s_sc.put(end, hide ? StreamCorr::kNone : base - (source ? s_c.br : s_c.back), move,
             (uint8_t)((source ? StreamCorr::kSloped : 0u) | startMarks(used <= need || used <= fixed)), (int32_t)uv);
    if (have) {
        s_rd.step((int32_t)uv, na, s_c.full, dt, cmd || hide, floor || hide, CapLogic::g_stillNf);
    }
    winAdd(s, uv, wide, have, dt);
    /* Output off: what the capacitor still gives back flows through the shunt too, -418 nA at 2 s and -89 nA at 18 s after
     * a 15 V walk [V] 26.192. The zero is taken without it, and not at all while it is large. */
    Cal::zeroStep(na - s_c.back, low, uv, s_c.back < CFG_CAL_AZ_BACK_NA && s_c.back > -CFG_CAL_AZ_BACK_NA);
    const uint8_t        top      = s[2].n != 0u ? 2u : s[1].n != 0u ? 1u : 0u;
    const bool           mixed    = (s[0].n != 0u) + (s[1].n != 0u) + (s[2].n != 0u) > 1;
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
        const int32_t e = na - (Relay::k1Closed() ? capNow() : s_c.na);   /* closed: as shown, so it lands on 0 */
        ZeroAll::see(top, e);
        CurCal::see(top, e);
        if (CalGuide::g_see) {
            CalGuide::see(e, top == 2u ? (int32_t)(wide / 1000) : e / 1000);   /* e ends at 2.147 A */
        }
        s_uzAcc += e;
        if (++s_uzAccN == (1u << CFG_UZ_BLOCK_SHIFT)) {
            s_uzBlk[s_uzI] = (int32_t)(s_uzAcc >> CFG_UZ_BLOCK_SHIFT);
            s_uzI          = (uint8_t)((s_uzI + 1u) & (CFG_UZ_BLOCKS - 1u));
            s_uzK          = s_uzK < CFG_UZ_BLOCKS ? (uint8_t)(s_uzK + 1u) : s_uzK;
            s_uzAcc        = 0;
            s_uzAccN       = 0u;
            if (s_uzPend) {
                (void)uzApply();
            }
        }
    }
    if (source && have && low && !Relay::k1Closed() && !moving) {
        ZeroSweep::see(na - s_c.na, uv);
    } else if (source && have && !mixed && !low && !Relay::k1Closed() && !moving) {
        ZeroSweep::seeWide(top, na - s_c.na, uv);
    }
    /* K1 open: nothing reaches the posts, so what is left after the tables and the model is the board's own draw */
    if (source && have && !mixed && !Relay::k1Closed() && !s_moved && s_stillUs >= s_holdUs && g_learn != 0u && !ZeroSweep::running()) {
        Cal::zeroLearn(top, na - s_c.na, uv / 1000u);
    }
}

PA_COLD bool CapModel::userZero()
{
    if (s_uzK != 0u) {
        return uzApply();
    }
    s_uzPend = true;
    return true;
}
PA_COLD void CapModel::userZeroOff()
{
    s_uzPend = false;
    const int32_t own = Cal::ownNa(s_uzTop);
    Cal::refClear();
    for (uint8_t k = 0u; own != 0 && k < s_uzK; k++) {   /* the blocks had it taken off */
        s_uzBlk[k] += own;
    }
    s_uzAcc += (int64_t)own * s_uzAccN;
}

PA_COLD void CapModel::show()
{
    Debug::printf("  cap: na %ld  model %ld (branches %ld)  dut %ld  moved %lu ms ago%s  still %lu ms  hold %lu ms  out %ld uV  k1 %u  back %ld\r\n",
                  (long)s_lastNa, (long)s_c.full, (long)s_c.br, (long)(s_lastNa - s_c.full), (unsigned long)(s_cmdUs / 1000u),
                  s_bad ? ", no reading" : "", (unsigned long)(s_stillUs / 1000u), (unsigned long)(s_holdUs / 1000u), (long)s_c.lastUv,
                  (unsigned)Relay::k1Closed(), (long)s_c.back);
}

bool CapModel::outUvNow(uint32_t &uv)
{
    if (s_us == 0u || usSince(s_us) > CFG_CAP_OUT_AGE_US || s_c.lastUv <= 0) {
        return false;
    }
    uv = (uint32_t)s_c.lastUv;
    return true;
}

namespace {
/* Relay open: nothing reaches the posts, so the true current is 0; everything the shunt sees is the board's own draw,
 * which is compensated and never shown (owner 12-17). It is learned meanwhile (Cal::zeroLearn) for when K1 closes. */
bool dead() { return !Relay::k1Closed() && CapModel::g_showDead == 0u; }
}  // namespace

void CapModel::mark(Mark &m) { s_rd.mark(m); }
bool CapModel::ready(Mark &m) { return dead() || Cal::capNf() == nullptr || s_rd.ready(m); }
bool CapModel::quick(uint32_t us) { return us < CFG_CAP_EDGE_US && s_cmdUs >= CFG_CAP_CMD_US; }

int32_t CapModel::clean(const Mark &a, const Mark &b, int32_t na)
{
    if (dead()) {
        return 0;
    }
    const int32_t i = Cal::capNf() == nullptr ? na : CapRead::reading(a, b, na);
    return i == kNone ? kNone : i - Cal::refNa();
}
int64_t CapModel::shown(const Mark &a, const Mark &b, int64_t na) { return na > kWide ? na - Cal::refNa() : clean(a, b, (int32_t)na); }
int64_t CapModel::shownNow(int64_t na) { return na > kWide ? na - Cal::refNa() : cleanNow((int32_t)na); }

/* OUT+ at rest: the branches alone. Its last move in 1 ms is only the noise of its samples there. */
int32_t CapModel::cleanNow(int32_t na)
{
    if (dead()) {
        return 0;
    }
    if (Cal::capNf() == nullptr) {
        return na - Cal::refNa();
    }
    return s_bad ? kNone : na - capNow() - Cal::refNa();
}
