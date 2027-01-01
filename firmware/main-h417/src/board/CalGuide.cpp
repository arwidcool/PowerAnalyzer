#include "board/CalGuide.h"

#include <string.h>

#include "board/Ads1115.h"
#include "board/Cal.h"
#include "board/CalMath.h"
#include "board/ChargePump.h"
#include "board/CurCal.h"
#include "board/LimitMode.h"
#include "board/OutputSeq.h"
#include "board/Ovp.h"
#include "board/Protect.h"
#include "board/SelfTest.h"
#include "board/Sense.h"
#include "board/Setpoints.h"
#include "board/SourceMode.h"
#include "board/ZeroSweep.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"

namespace CalGuide {
bool g_see;
}

namespace {

using CalGuide::Note;
using CalGuide::Part;
using CalGuide::St;

enum class Ph : uint8_t { Base, Test, Points, Tie };
enum : uint8_t { kTodo, kTaken, kSkipped, kOverVolt, kOverCurr, kOverPower, kHot };

constexpr uint8_t kMost = 25u, kFine = 57u;
struct Pt {
    int32_t m, u;      /* meter and unit: uV, or nA, HIGH and the limit uA */
    int32_t f, d;      /* volts: fast reading, what the DAC's table says. Currents: the meter's volts */
};
struct Plan {
    uint32_t mv, ask;  /* ask in the unit of Pt */
};
struct Room {          /* CurCal's table: only one of the two runs */
    Pt      p[kMost];
    Plan    plan[5];
    uint8_t st[kMost];
};
static_assert(sizeof(Room) <= 2u * CFG_CAL_ZL_MAX * sizeof(int32_t), "CurCal's table is the room");
inline Room &rm() { return *reinterpret_cast<Room *>(CurCal::room()); }

PA_COLD_DATA const uint16_t kFew[]  = {100u, 270u, 2000u, 5000u, 8000u, 11000u, 12500u, 13300u, 14000u, 15000u};
PA_COLD_DATA const uint16_t kMany[] = {100u,  270u,  500u,   1000u,  1500u,  2000u,  3000u,  4000u,  5000u,  6000u,  7000u,  8000u, 9000u,
                                       10000u, 11000u, 11500u, 12000u, 12500u, 12750u, 13000u, 13250u, 13500u, 14000u, 14500u, 15000u};
PA_COLD_DATA const uint16_t kBetween[] = {300u, 3500u, 6500u, 12250u, 14500u};
PA_COLD_DATA const uint32_t kLimUa[5]  = {1000u, 10000u, 100000u, 1000000u, 3000000u};
static_assert(sizeof(kMany) / sizeof(kMany[0]) == kMost, "room for them");

St       s_st;
Part     s_part;
CalGuide::Set s_set;
Ph       s_ph;
Note     s_note;
bool     s_open;            /* the output is ours */
bool     s_reload;          /* the stored calibration still has to come back */
bool     s_based;           /* LOW: the meter's own current is known: nA at two voltages, volts on the meter and amps on no load */
struct Own {
    int32_t mv, na;
} s_own[2];
bool     s_dev;             /* the current is not what it was at this point */
bool     s_tied;            /* OUT+ on SENSE+ */
bool     s_sense;           /* the user's */
LimitLogic::Set s_lim;
uint32_t s_mv, s_ua;
uint8_t  s_k, s_n;
uint32_t s_mOhm, s_mW, s_asked;
uint32_t s_cmdMs, s_ms, s_waitMs, s_fromMv;
uint16_t s_block;           /* of a calibration on its way in, 0 = none */
int64_t  s_sure;            /* a value asked about: taken when it comes again */
int32_t  s_digit;           /* the coarsest last digit of the meter, uV */

/* the mean since both stand still */
struct Mean {
    int64_t  na, uv;
    uint32_t n, nUv, ms;
};
Mean     s_m;
int64_t  s_live, s_was;     /* nA: the last 64 ms, the point's first mean */
int32_t  s_liveUv;
uint16_t s_code;
struct {
    int64_t na;
    int32_t uv, slow;
    bool    ok;
} s_prev;

int32_t      s_cx[kMost], s_cr[kMost];
CalMath::Corr s_c;          /* the last correction of the voltage */
int32_t      s_g[3];        /* of each range */
int32_t      s_tieX[2], s_tieUv[2];
uint8_t      s_ties, s_limGot;

inline bool amps() { return s_part >= CalGuide::Low && s_part <= CalGuide::High; }
inline uint8_t rng() { return (uint8_t)(s_part - CalGuide::Low); }
inline bool load() { return s_mOhm == 0u; }   /* an electronic load */
inline bool inUa() { return s_part >= CalGuide::High; }

PA_COLD uint32_t setMv(uint8_t k)
{
    return s_part == CalGuide::Volt   ? (s_set == CalGuide::Set::Few ? kFew : s_set == CalGuide::Set::Many ? kMany : kBetween)[k]
           : s_part == CalGuide::Fine ? ((k + 1u) * (1u << CFG_ATAB_SHIFT) + 500u) / 1000u
           : s_part == CalGuide::Zero ? 0u
                                      : rm().plan[k].mv;
}

PA_COLD void mean0()
{
    s_m    = {};
    s_m.ms = millis();
    s_code = Setpoints::vsetCode();
    Ads1115::meanReset(Ads1115::Mean::Cal);
}

PA_COLD void to(St s, Note n = Note::None)
{
    s_st   = s;
    s_note = n;
    s_ms   = millis();
}

PA_COLD void off()
{
    CalGuide::g_see = false;
    if (s_tied) {
        Ads1115::captureEnd();
        SelfTest::cal(false);
        s_tied = false;
    }
    if (CurCal::runs()) {
        CurCal::halt();
    }
    ChargePump::giveBack();
    OutputSeq::off();
}

PA_COLD void wire(Note n)
{
    off();
    to(St::Wire, n);
}

/* The end of it all */
PA_COLD void end(Note n)
{
    if (!s_open) {
        return;
    }
    off();
    s_open = false;
    (void)OutputSeq::setMv(s_mv);
    (void)OutputSeq::setUa(s_ua);
    (void)Sense::enable(s_sense);
    LimitMode::set(s_lim);
    s_reload = Cal::unsaved();
    to(St::Idle, n);
}

PA_COLD uint32_t topMv()
{
    const uint32_t a = OutputSeq::maxMv(), b = Ovp::limitMv() - CFG_CGUIDE_OVP_MV;
    return a < b ? a : b;
}
PA_COLD uint32_t topUa()
{
    const uint32_t a = OutputSeq::maxUa(), b = Protect::overMa() * 1000u;
    return (uint32_t)((uint64_t)(a < b ? a : b) * 10u / 11u);
}

/* What the resistor may have, mV: 80 % of its power */
PA_COLD uint32_t powerMv()
{
    const uint64_t v2 = (uint64_t)s_mW * s_mOhm * 4u / 5u;   /* uW x ... : mW x mOhm = (mV)^2 / 1000 x 1000 */
    uint32_t       v = 0u;
    for (uint32_t b = 1u << 14; b != 0u; b >>= 1) {
        if ((uint64_t)(v + b) * (v + b) <= v2) {
            v += b;
        }
    }
    return v;
}
PA_COLD bool hot(uint32_t mv, uint32_t ua) { return mv < CFG_VPRE_FLOOR_MV && (uint64_t)(CFG_VPRE_FLOOR_MV + CFG_LDO_DROP_MIN_MV - mv) * ua > CFG_CGUIDE_HEAT_MW * 1000000ull; }

/* The points with this load. false = not one */
PA_COLD bool plan()
{
    static PA_COLD_DATA const uint8_t  kPart[3][4] = {{50u, 100u}, {25u, 50u, 75u, 100u}, {65u}};
    static PA_COLD_DATA const uint8_t  kN[3]       = {2u, 4u, 1u};
    static PA_COLD_DATA const uint32_t kTop[3]     = {CFG_ZALL_LOW_UA, CFG_ZALL_MID_UA, 3000000u};
    Room &r = rm();
    memset(r.st, kTodo, sizeof(r.st));
    const uint32_t top = topMv(), volts = load() ? 0u : powerMv(), cap = volts < top ? volts : top;
    if (s_part == CalGuide::Lim) {
        s_n = 5u;
        bool any = false;
        for (uint8_t k = 0u; k < 5u; k++) {
            const uint32_t i = kLimUa[k], v = (uint32_t)((uint64_t)i * s_mOhm / 1000000u);
            r.plan[k] = {v * 13u / 10u, i};
            r.st[k]   = i > topUa() ? kOverCurr : v > volts ? kOverPower : v * 13u / 10u > top ? kOverVolt : v < 100u || hot(v, i) ? kHot : kTodo;
            any       = any || r.st[k] == kTodo;
        }
        return any;
    }
    const uint8_t w = (uint8_t)s_set, q = rng();
    uint32_t      most = kTop[q] < topUa() ? kTop[q] : topUa();
    uint32_t      mv   = top < CFG_CGUIDE_LOAD_MV ? top : CFG_CGUIDE_LOAD_MV;
    if (load()) {
        const uint64_t p = (uint64_t)s_mW * 1000000u / mv;
        most             = p < most ? (uint32_t)p : most;
    } else {
        const uint64_t i = (uint64_t)cap * 1000000u / s_mOhm;
        most             = i < most ? (uint32_t)i : most;
    }
    s_n = kN[w];
    if (most < kTop[q] / 20u || (q == 2u && most < CFG_CAL_HI_KNEE_UA * 2) || (load() && mv < 2000u)) {
        return false;
    }
    for (uint8_t k = 0u; k < s_n; k++) {
        uint64_t na = (uint64_t)most * 10u * kPart[w][k];
        if (q == 0u && na * s_mOhm / 1000000000u > CFG_CGUIDE_JUMP_MV && na * s_mOhm / 1000000000u < CFG_CCAL_JUMP_HI_MV + 100u) {
            na = (uint64_t)CFG_CGUIDE_JUMP_MV * 1000000000u / s_mOhm;   /* LOW's zero has its jump there */
        }
        const uint32_t ua = (uint32_t)(na / 1000u);
        mv                = load() ? mv : (uint32_t)(na * s_mOhm / 1000000000u);
        r.plan[k]         = {mv, q == 2u ? ua : (uint32_t)na};
        r.st[k]           = hot(mv, ua) ? kHot : mv < 100u ? kOverVolt : kTodo;
    }
    return r.st[s_n - 1u] == kTodo;
}

PA_COLD void run(uint32_t mv, uint32_t ua, Ph ph)
{
    s_ph     = ph;
    s_fromMv = OutputSeq::state() == OutputSeq::St::Off ? 0u : OutputSeq::mv();
    s_waitMs = s_part == CalGuide::Fine ? CFG_CGUIDE_FINE_MS : CFG_CGUIDE_SETTLE_MS + (mv > s_fromMv ? mv - s_fromMv : s_fromMv - mv) * CFG_CGUIDE_SETTLE_MS_V / 1000u;
    const uint32_t most = OutputSeq::maxUa();
    const char    *no   = OutputSeq::setUa(ua < most ? ua : most);
    no                  = no != nullptr ? no : OutputSeq::setMv(mv);
    no                  = no != nullptr ? no : OutputSeq::on();
    if (no != nullptr) {
        end(Note::TurnedOff);
        return;
    }
    s_live = s_was = s_liveUv = 0;
    s_prev.ok = s_dev = false;
    CalGuide::g_see = true;
    to(s_part == CalGuide::Fine || s_part == CalGuide::Lim || ph == Ph::Base ? St::Run : St::Move);
    mean0();
}

/* Point s_k, or the next one that can be done */
PA_COLD void go()
{
    Room &r = rm();
    while (s_k < s_n && (s_part == CalGuide::Fine ? setMv(s_k) > topMv() : r.st[s_k] > kTaken)) {
        s_k++;
    }
    s_sure = INT64_MIN / 2;
    if (s_k >= s_n) {
        s_k = s_n != 0u ? (uint8_t)(s_n - 1u) : 0u;
        if (s_ph == Ph::Base) {
            s_based = true;
            wire(Note::On);
            return;
        }
        off();
        to(St::Done);
        return;
    }
    if (!amps() && s_part != CalGuide::Lim) {
        run(setMv(s_k), CFG_CCAL_ISET_UA, Ph::Points);
        return;
    }
    const uint32_t ask = r.plan[s_k].ask, ua = inUa() ? ask : ask / 1000u;
    if (s_ph == Ph::Base) {
        run(r.plan[s_k].mv, CFG_CCAL_ISET_UA, Ph::Base);
        ChargePump::lend(ChargePump::Range::Low);
        return;
    }
    run(r.plan[s_k].mv, ua + ua / 4u + 5000u, Ph::Points);
    if (amps()) {
        ChargePump::lend(rng() == 0u ? ChargePump::Range::Low : rng() == 1u ? ChargePump::Range::Mid : ChargePump::Range::High);
    } else {
        Setpoints::isetSetUa(ua, false);   /* the plain law: what flows then is the point */
    }
    if (s_part != CalGuide::Lim && load()) {
        s_st = St::Set;
    }
}

/* The mean of this point so far, 2 s of it at least */
PA_COLD bool means(int64_t &na, int32_t &uv, int32_t &slow)
{
    if (msSince(s_m.ms) >= 2000u && s_m.n != 0u && s_m.nUv != 0u && Ads1115::meanN(Ads1115::Mean::Cal) > 200u) {
        na   = s_m.na / (int64_t)s_m.n;
        uv   = (int32_t)(s_m.uv / (int64_t)s_m.nUv);
        slow = Cal::tapUv(1u, Ads1115::meanOutUv(Ads1115::Mean::Cal));
        return true;
    }
    na   = s_prev.na;
    uv   = s_prev.uv;
    slow = s_prev.slow;
    return s_prev.ok;
}

PA_COLD int32_t own(int32_t mv)
{
    const Own *o = s_own;
    return rng() != 0u || o[1].mv <= o[0].mv ? 0 : o[0].na + (int32_t)((int64_t)(o[1].na - o[0].na) * (mv - o[0].mv) / (o[1].mv - o[0].mv));
}

PA_COLD const char *odd(int64_t m, int64_t u, int64_t tol)
{
    const auto far = [tol](int64_t a, int64_t b) { return a - b > tol || b - a > tol; };
    return !far(m, u) ? nullptr : m < 0 ? "negative" : !far(m / 1000, u) || !far(m * 1000, u) ? "a thousand times off" : m <= u / 50 ? "nothing measured" : "too far off";
}

/* Against the points before it: volts on their straight line, amps in the same proportion */
PA_COLD bool sure(int64_t m, int32_t u)
{
    const Room &r = rm();
    uint8_t     a = 0xFFu, b = 0xFFu;
    for (uint8_t k = 0u; k < s_k; k++) {
        if (r.st[k] == kTaken) {
            a = a == 0xFFu ? k : a;
            b = k;
        }
    }
    const int64_t e = m - u;
    if (a == 0xFFu) {
        return true;
    }
    const int32_t x = r.p[b].u, eb = r.p[b].m - x;
    int64_t       d;
    if (amps()) {
        d = e - (int64_t)eb * u / x;
        return d * 250 <= u && d * -250 <= u;   /* 0.4 % */
    }
    if (x - r.p[a].u < (u - x) / 2) {
        return true;
    }
    d = e - eb - ((int64_t)eb - (r.p[a].m - r.p[a].u)) * (u - x) / (x - r.p[a].u);
    const int64_t most = CFG_CGUIDE_SURE_UV + (u - x) / 2000 + 2 * s_digit;
    return d <= most && d >= -most;
}

PA_COLD void taken()
{
    Room &r = rm();
    if (s_part == CalGuide::Volt && s_set != CalGuide::Set::Check && s_ties < 2u && (s_ties == 0u ? r.p[s_k].m > 900000 : setMv(s_k) >= 10000u && (s_k + 1u == s_n || r.st[s_k + 1u] > kTaken)) &&
        !SelfTest::running()) {
        s_ph   = Ph::Tie;
        s_tied = true;
        SelfTest::cal(true);
        Ads1115::captureStart(0u);
        to(St::Move);
        return;
    }
    s_k++;
    go();
}

/* A point or the wiring test has come to rest */
PA_COLD void there()
{
    Room         &r = rm();
    int64_t       na;
    int32_t       uv, slow;
    const int64_t ma = s_live / 1000000, mv = s_liveUv / 1000, set = (int64_t)OutputSeq::mv();
    if (s_ph == Ph::Test) {
        const int64_t want = load() ? 0 : set * 1000000000 / s_asked;   /* nA */
        if (load()) {
            if (ma > 5) {
                wire(mv < set / 2 ? Note::Short : Note::LoadOn);
                return;
            }
        } else if (mv < set / 2) {
            wire(mv < 50 || mv * 2 < ma ? Note::Short : Note::Strong);
            return;
        } else if (s_live < want / 5) {
            wire(Note::NoLoad);
            return;
        } else if (s_live > want * 2) {
            wire(Note::Strong);
            return;
        } else {
            s_mOhm = (uint32_t)((int64_t)s_liveUv * 1000000 / s_live);
            if (!plan()) {
                wire(Note::Weak);
                return;
            }
            if (amps()) {
                s_was = s_live;
                to(St::Test);
                return;
            }
        }
        s_k = 0u;
        go();
        return;
    }
    if (!amps() && s_part != CalGuide::Lim) {
        if (s_live > CFG_CCAL_LOAD_NA * 5 + mv * 2) {   /* a meter of 0.5 MOhm is let pass */
            wire(mv < set / 2 && ma > 20 ? Note::Short : Note::LoadOn);
            return;
        }
    } else if (s_ph == Ph::Base && s_live > CFG_CCAL_LOAD_NA * 5 + mv * 2) {
        wire(Note::LoadOn);
        return;
    }
    if (s_st != St::Run) {
        if (s_was == 0) {
            s_was = s_live;
        }
        s_st = St::Read;
        return;
    }
    if (!means(na, uv, slow)) {
        return;
    }
    if (s_part == CalGuide::Fine) {
        Cal::fine(slow - uv, slow - Setpoints::outUv(Setpoints::vsetCode()));
    } else if (s_ph == Ph::Base) {
        s_own[s_k != 0u ? 1u : 0u] = {(int32_t)setMv(s_k), (int32_t)na};
    } else {
        r.p[s_k].u = (int32_t)(na / 1000);
        r.p[s_k].m = (int32_t)kLimUa[s_k];
        r.st[s_k]  = uv / 1000 < (int32_t)setMv(s_k) * 9 / 10 ? kTaken : kSkipped;   /* the limit has it, else the load let go */
    }
    s_k++;
    go();
}

PA_COLD void tie()
{
    const uint32_t t = msSince(s_ms);
    if (t < 400u) {
        Ads1115::meanReset(Ads1115::Mean::Cal);
        return;
    }
    const bool have = Ads1115::streamCh() == 0u && Ads1115::meanN(Ads1115::Mean::Cal) >= 512u;
    if ((!have && t < 4000u) || SelfTest::running()) {
        return;
    }
    if (have) {
        s_tieX[s_ties]  = Ads1115::meanOutUv(Ads1115::Mean::Cal);
        s_tieUv[s_ties] = rm().p[s_k].m;
        s_ties++;
    }
    Ads1115::captureEnd();
    SelfTest::cal(false);
    s_tied = false;
    s_k++;
    go();
}

/* The output is on for a point */
PA_COLD void step()
{
    const uint32_t t = msSince(s_ms);
    if (OutputSeq::state() == OutputSeq::St::Off) {
        end(Note::TurnedOff);
        return;
    }
    if (s_ph == Ph::Tie) {
        tie();
        return;
    }
    if (OutputSeq::state() != OutputSeq::St::On || !OutputSeq::settled()) {
        mean0();
        if (t > 20000u) {
            end(Note::NotSettled);
        } else if (OutputSeq::state() != OutputSeq::St::On) {
            s_waitMs = t + CFG_CGUIDE_SETTLE_MS;
        }
        return;
    }
    if (s_part != CalGuide::Lim && s_code != Setpoints::vsetCode()) {   /* nudged */
        mean0();
        s_prev.ok = false;
        return;
    }
    const uint32_t age = msSince(s_m.ms);
    if (s_st == St::Set) {   /* the electronic load */
        const int64_t want = (int64_t)rm().plan[s_k].ask * (inUa() ? 1000 : 1), d = s_live > want ? s_live - want : want - s_live;
        const bool    low  = s_liveUv / 1000 < (int32_t)setMv(s_k) / 2;
        s_note             = low ? Note::Strong : Note::None;
        if (low || d > want / 10) {
            mean0();
        } else if (age > 2000u) {
            there();
        }
        return;
    }
    if (s_st == St::Move || s_st == St::Run) {
        if (t < s_waitMs) {
            mean0();
        } else if (age >= 1000u) {
            there();
        }
        return;
    }
    if (amps()) {
        const int64_t d   = s_live - s_was;
        const bool    dev = d > s_was / 50 + 2000 || d < -s_was / 50 - 2000;
        if (dev != s_dev) {
            s_dev     = dev;
            s_note    = Note::None;
            s_prev.ok = false;
            mean0();
        } else if (dev && age >= 1000u) {   /* gone for good, or another one that stays */
            s_note = s_live < s_was / 10 ? Note::Open : Note::Moved;
            if (s_note == Note::Moved) {
                s_was = s_live;
                s_dev = false;
                mean0();
            }
        }
        if (dev) {
            return;
        }
    }
    if (age >= 5000u) {
        int64_t na;
        int32_t uv, slow;
        s_prev.ok = means(na, uv, slow);
        s_prev.na = na;
        s_prev.uv = uv;
        s_prev.slow = slow;
        mean0();
    }
}

PA_COLD void work()
{
    if (s_reload && !Cal::saveBusy()) {
        s_reload = Cal::guideAbort() != nullptr;
    }
    if (!s_open) {
        if (s_block != 0u && msSince(s_cmdMs) > CFG_CGUIDE_LOST_MS) {
            CalGuide::abort();
        }
        return;
    }
    if (s_st != St::Save && msSince(s_cmdMs) > CFG_CGUIDE_LOST_MS) {
        end(Note::Lost);
        return;
    }
    switch (s_st) {
    case St::Save:
        if (!Cal::saveBusy()) {
            end(Cal::saveFailed() ? Note::SaveFailed : Note::Saved);
        }
        break;
    case St::Move:
    case St::Set:
    case St::Test:
    case St::Read: step(); break;
    case St::Run:
        if (s_part != CalGuide::Zero) {
            step();
        } else if (!CurCal::runs()) {
            CurCal::Now n;
            CurCal::now(n);
            if (n.st == CurCal::St::Done) {
                to(St::Done);
            } else if (n.st == CurCal::St::Load) {
                wire(Note::LoadOn);
            } else {
                end(Note::TurnedOff);
            }
        }
        break;
    default: break;
    }
}

PA_COLD void touch() { s_cmdMs = millis(); }

}  // namespace

void CalGuide::see(uint8_t, int64_t na)
{
    s_m.na += na;
    s_m.n++;
    s_live += (na - s_live) / 64;
}
void CalGuide::seeUv(int32_t uv)
{
    s_m.uv += uv;
    s_m.nUv++;
    s_liveUv += (uv - s_liveUv) / 64;
}

void CalGuide::task()
{
    if (s_open || s_reload || s_block != 0u) {
        work();
    }
}

bool CalGuide::busy() { return s_open || s_block != 0u; }

PA_COLD const char *CalGuide::start(Part p, Set s, uint32_t milliOhm, uint32_t mW)
{
    if (CurCal::runs() || s_block != 0u) {
        return "calibrating";
    }
    if (SourceMode::active()) {
        return "battery or sequence on";
    }
    if (s_st == St::Save || s_reload || Cal::saveBusy()) {
        return "busy";
    }
    if (p == Low && milliOhm == 0u) {
        return "use a resistor";
    }
    if (p == Lim && milliOhm == 0u) {
        return "use a resistor";
    }
    touch();
    if (!s_open) {
        s_mv     = OutputSeq::mv();
        s_ua     = OutputSeq::ua();
        s_sense  = Sense::on();
        s_lim    = LimitMode::get();
        s_open   = true;
        s_limGot = 0u;
        s_c      = {};
        memset(s_g, 0, sizeof(s_g));
        memset(s_own, 0, sizeof(s_own));
        (void)Sense::enable(false);
        LimitMode::set({LimitLogic::Hold, s_lim.ms});
        Cal::refClear();
        ZeroSweep::yield();
    }
    s_part  = p;
    s_set   = s;
    s_mOhm  = s_asked = milliOhm;
    s_mW    = mW;
    s_k     = 0u;
    s_n     = 0u;
    s_based = p != Low || (s == Set::Check && s_own[1].mv != 0);
    s_digit = 0;
    s_ties  = 0u;
    Room &r = rm();
    if (p != Zero) {
        memset(&r, 0, sizeof(r));
    }
    bool any = p == Zero;
    if (p == Volt || p == Fine) {
        s_n = p == Fine ? kFine : s == Set::Few ? 10u : s == Set::Many ? kMost : 5u;
        for (uint8_t k = 0u; k < s_n; k++) {
            const bool over = setMv(k) > topMv();
            any             = any || !over;
            if (p == Volt) {
                r.st[k] = over ? kOverVolt : kTodo;
            }
        }
        any = any && (p == Fine || setMv(2u) <= topMv());
    } else if (p != Zero) {
        any = plan();
    }
    if (!any) {
        off();
        to(St::Idle);
        return "limits too low";
    }
    wire(p < Low || !s_based ? Note::Off : Note::On);
    return nullptr;
}

PA_COLD const char *CalGuide::next()
{
    touch();
    if (s_st == St::Test) {
        s_k = 0u;
        go();
        return nullptr;
    }
    if (s_st != St::Wire) {
        return "nothing to go on with";
    }
    if (s_part == Zero) {
        const char *no = CurCal::start(false);
        if (no == nullptr) {
            to(St::Run);
        }
        return no;
    }
    if (s_part == Volt || s_part == Fine) {
        s_ph = Ph::Points;
        go();
    } else if (!s_based) {
        s_ph = Ph::Base;
        s_k  = 0u;
        go();
    } else {
        const uint32_t two = load() ? CFG_CCAL_ISET_UA : 1000000000u / s_asked;   /* 1 V over the resistor: twice what flows */
        run(CFG_CGUIDE_TEST_MV, two < 10000u ? 10000u : two, Ph::Test);
    }
    return nullptr;
}

PA_COLD const char *CalGuide::take()
{
    touch();
    if (s_st != St::Read) {
        return "not still yet";
    }
    s_prev.ok = false;
    mean0();
    return nullptr;
}

PA_COLD const char *CalGuide::value(int64_t m, int32_t mUv, bool haveUv, int32_t digitUv)
{
    touch();
    int64_t na   = s_live;
    int32_t uv   = s_liveUv, slow = s_liveUv;
    if ((s_st != St::Read && s_st != St::Test) || s_dev || (s_st == St::Read && !means(na, uv, slow))) {
        return "not still yet";
    }
    Room &r = rm();
    if (haveUv) {
        const int32_t tol = slow / 33 + 50000;
        if (mUv - slow > tol || slow - mUv > tol) {
            return mUv < 0 ? "negative" : "volts too far off";
        }
    }
    const int32_t u   = !amps() ? slow : (int32_t)((na - own(slow / 1000)) / (inUa() ? 1000 : 1));
    const int64_t v   = inUa() ? (m + 500) / 1000 : m;
    static PA_COLD_DATA const int32_t kTol[3] = {3000, 50000, 5000};
    const int64_t tol = amps() ? (int64_t)u / (s_st == St::Test ? 20 : 33) + kTol[rng()] : (int64_t)u / 50 + 30000;
    if (const char *no = odd(v, u, tol)) {
        return no;
    }
    if (s_st == St::Test) {
        return next();
    }
    s_digit = digitUv > s_digit ? digitUv : s_digit;
    const int64_t near = amps() ? u / 1000 + 1 : 1000 + 2 * s_digit;
    if ((v - s_sure > near || s_sure - v > near) && !sure(v, u)) {
        s_sure = v;
        return "sure?";
    }
    Pt &p = r.p[s_k];
    p     = amps() ? Pt{(int32_t)v, u, haveUv ? mUv : 0, 0} : Pt{(int32_t)v, u, uv, Setpoints::outUv(Setpoints::vsetCode())};
    r.st[s_k] = kTaken;
    taken();
    return nullptr;
}

PA_COLD const char *CalGuide::skip()
{
    touch();
    if (s_st != St::Read && s_st != St::Set && s_st != St::Move) {
        return "no point";
    }
    if (s_ph != Ph::Tie) {
        rm().st[s_k] = kSkipped;
        s_k++;
        go();
    }
    return nullptr;
}

PA_COLD const char *CalGuide::back()
{
    touch();
    uint8_t k = s_st == St::Done ? (uint8_t)(s_k + 1u) : s_k;
    Room   &r = rm();
    if ((s_st != St::Read && s_st != St::Set && s_st != St::Done) || (s_part != Volt && !amps()) || (amps() && s_st == St::Done)) {
        return "no point";
    }
    do {
        if (k == 0u) {
            return "no point";
        }
        k--;
    } while (r.st[k] > kSkipped);
    r.st[k] = kTodo;
    s_k     = k;
    s_ph    = Ph::Points;
    s_ties  = 0u;
    go();
    return nullptr;
}

PA_COLD const char *CalGuide::apply()
{
    touch();
    if (s_st != St::Done) {
        return "not done yet";
    }
    Room   &r = rm();
    uint8_t n = 0u, got = 0u;
    for (uint8_t k = 0u; k < s_n && k < kMost; k++) {
        n = (uint8_t)(n + (r.st[k] == kTaken ? 1u : 0u));
    }
    if (s_set == Set::Check && s_part != Fine && s_part != Zero && s_part != Lim) {
        /* only looked at */
    } else if (s_part == Volt) {
        if (n < 3u) {
            return "too few points";
        }
        for (uint8_t w = 3u; w-- != 0u;) {   /* the slow reading last: its correction is kept */
            n = 0u;
            for (uint8_t k = 0u; k < s_n; k++) {
                const Pt     &p = r.p[k];
                const int32_t x = w == Cal::kSlow ? p.u : w == Cal::kFast ? p.f : p.d;
                if (r.st[k] == kTaken && (w == Cal::kDac || setMv(k) > 262u) && (n == 0u || x > s_cx[n - 1u])) {
                    s_cx[n]   = x;
                    s_cr[n++] = p.m - x;
                }
            }
            s_c = CalMath::corrOf(s_cx, s_cr, n, s_digit);
            const Pt     &p = r.p[0];   /* 0.1 V: between the first two points of the table */
            const int32_t x = w == Cal::kSlow ? p.u : p.f;
            const bool    low = w != Cal::kDac && r.st[0] == kTaken;
            Cal::bend((Cal::Volts)w, s_c, low ? x : 0, low ? p.m - x - CalMath::corrAt(s_c, x) : 0);
        }
        if (s_ties == 2u) {
            Cal::senseTie(s_tieX, s_tieUv);
        }
    } else if (amps()) {
        if (n < 2u) {
            return "too few points";
        }
        int64_t xx = 0, xy = 0;
        for (uint8_t k = 0u; k < s_n; k++) {
            const Pt &p = r.p[k];
            if (r.st[k] == kTaken) {
                xx += (int64_t)p.u * p.u;
                xy += (int64_t)p.u * (p.m - p.u);
            }
        }
        s_g[rng()] = CalMath::slopeQ24(xy, xx);
        Cal::gain(rng(), s_g[rng()]);
    } else if (s_part == Lim) {
        int32_t ua[5];
        for (uint8_t k = 0u; k < 5u; k++) {
            ua[k] = r.p[k].u;
            got   = (uint8_t)(got | (r.st[k] == kTaken ? 1u << k : 0u));
        }
        if (got == 0u) {
            return "too few points";
        }
        Cal::limits(ua, got, s_limGot == 0u);
        s_limGot |= got;
    }
    to(St::Idle, Note::Applied);
    return nullptr;
}

PA_COLD const char *CalGuide::save(uint32_t date)
{
    touch();
    if (s_st != St::Idle) {
        return "a part still runs";
    }
    if (!Cal::unsaved() || s_reload) {
        return "nothing to save";
    }
    if (!s_open) {   /* a calibration read back from the PC */
        s_mv    = OutputSeq::mv();
        s_ua    = OutputSeq::ua();
        s_sense = Sense::on();
        s_lim   = LimitMode::get();
        s_open  = true;
    }
    const char *no = Cal::guideSave(date);
    if (no == nullptr) {
        to(St::Save);
    }
    return no;
}

/* One block of the calibration from the PC, in order. The output stays off; a wrong end brings the stored one back */
PA_COLD const char *CalGuide::dataIn(uint16_t n, const char *hex)
{
    touch();
    if (s_st != St::Idle || s_reload || Cal::saveBusy() || OutputSeq::state() != OutputSeq::St::Off || CurCal::runs()) {
        return "busy";
    }
    if (n != 1u && n != s_block + 1u) {
        return "order";
    }
    s_block     = n;
    uint32_t at = (n - 1u) * CFG_CGUIDE_BLOCK;
    for (; *hex != '\0'; at++) {
        uint8_t v = 0u;
        for (uint8_t i = 0u; i < 2u; i++) {
            const char c = *hex != '\0' ? *hex++ : '?';
            const int  d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0) {
                s_reload = true;
                s_block  = 0u;
                return "damaged";
            }
            v = (uint8_t)(v << 4 | d);
        }
        if (uint8_t *const b = Cal::image(at)) {
            *b = v;
        }
    }
    return nullptr;
}

PA_COLD const char *CalGuide::dataEnd(uint32_t bytes, uint32_t crc)
{
    touch();
    const char *no = s_block == 0u ? "order" : bytes != 0u && (Cal::image(bytes - 1u) == nullptr || Cal::image(bytes) != nullptr) ? "other firmware" : Cal::imageCrc() != crc ? "damaged" : nullptr;
    if (no != nullptr) {
        s_reload = s_block != 0u;
    } else {
        Cal::imageIn();
        s_note = Note::Restored;
    }
    s_block = 0u;
    return no;
}

PA_COLD void CalGuide::abort()
{
    if (s_open) {
        end(Note::Aborted);
    } else if (Cal::unsaved() || s_block != 0u) {
        s_reload = true;
        s_note   = Note::Aborted;
    }
    s_block = 0u;
}

PA_COLD void CalGuide::now(Now &n)
{
    touch();
    const bool on = g_see;
    n = {s_st, s_part, s_note, 0u, s_n, 0u, 0u, 0u, on ? s_liveUv : 0, on ? s_live : 0, 0u, 0u};
    const Room &r = rm();
    if (s_part != Zero && s_part != Fine && s_st != St::Idle) {
        for (uint8_t k = 0u; k < s_n; k++) {
            n.out = (uint8_t)(n.out + (r.st[k] >= kOverVolt ? 1u : 0u));
        }
    }
    const uint32_t t = msSince(s_ms);
    uint32_t       ms = 0u;
    if (on) {
        const bool pts = s_ph == Ph::Points || s_ph == Ph::Tie;
        n.k     = pts ? (uint8_t)(s_k + 1u) : 0u;
        n.setMv = s_ph == Ph::Test ? CFG_CGUIDE_TEST_MV : setMv(s_k);
        n.ask   = pts && s_part > Zero ? r.plan[s_k].ask : 0u;
        ms      = s_st == St::Move || s_st == St::Run ? (s_waitMs + 1000u > t ? s_waitMs + 1000u - t : 1000u) : 0u;
        ms += s_part == Fine ? (uint32_t)(s_n - s_k) * (CFG_CGUIDE_FINE_MS + 2200u) : 0u;
        const uint32_t age = msSince(s_m.ms);
        n.still = s_st == St::Read || s_st == St::Test ? (uint16_t)((age + (s_prev.ok ? 5000u : 0u)) / 1000u) : 0u;
    } else if (s_part == Zero && s_st == St::Run) {
        CurCal::Now c;
        CurCal::now(c);
        ms = c.leftS * 1000u;
    }
    n.left = (uint16_t)((ms + 999u) / 1000u);
}

PA_COLD bool CalGuide::point(uint8_t n, Point &q)
{
    touch();
    if (n == 0u || n > s_n || s_part == Fine || s_part == Zero) {
        return false;
    }
    const uint8_t k = (uint8_t)(n - 1u);
    const Room   &r = rm();
    const Pt     &p = r.p[k];
    q = {r.st[k], setMv(k), s_part == Volt ? 0u : r.plan[k].ask, p.m, s_part == Volt ? 0 : p.f, p.u, 0, inUa()};
    if (q.st != kTaken || s_part == Lim) {
        return true;
    }
    const bool    check = s_set == Set::Check, in = s_st == St::Idle;
    const int32_t c = s_part == Volt ? CalMath::corrAt(s_c, p.u) : (int32_t)(((int64_t)p.u * s_g[rng()]) >> 24);
    q.was = check ? p.u - c : p.u;
    q.is  = check ? p.u : in ? p.u + c : 0;
    return true;
}
