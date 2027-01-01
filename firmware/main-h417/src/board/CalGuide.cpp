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
    int32_t m, u;      /* meter and unit: uV, or in LOW and MID nA, else uA */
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
PA_COLD Room &rm() { return *reinterpret_cast<Room *>(CurCal::g_room); }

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
int32_t  s_sure;            /* a value asked about: taken when it comes again */
int32_t  s_digit;           /* the coarsest last digit of the meter, uV */

/* the mean since both stand still */
struct Mean {
    int64_t  i, uv;
    uint32_t n, nUv, ms;
};
Mean     s_m;
int32_t  s_i16, s_uv16;     /* of the last 16 ms, 16 times */
int32_t  s_was;             /* the current at this point when it stood still */
uint16_t s_code;
struct Got {
    int32_t i, uv, slow;
    bool    ok;
} s_prev;

int32_t      s_cx[kMost], s_cr[kMost];
CalMath::Corr s_c;          /* the last correction of the voltage */
int32_t      s_c0;          /* ... and what 0.1 V gets on top of it */
int32_t      s_g[3];        /* of each range */
int32_t      s_tieX[2], s_tieUv[2];
uint8_t      s_ties, s_limGot;

inline bool amps() { return s_part >= CalGuide::Low && s_part <= CalGuide::High; }
inline uint8_t rng() { return (uint8_t)(s_part - CalGuide::Low); }
inline bool load() { return s_mOhm == 0u; }   /* an electronic load */
inline bool inUa() { return s_part != CalGuide::Low && s_part != CalGuide::Mid; }
inline int32_t live() { return s_i16 / 16; }
inline int32_t liveUv() { return s_uv16 / 16; }
PA_COLD int32_t part(int32_t a, int32_t b, int32_t c) { return (int32_t)((int64_t)a * b / c); }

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
    Ads1115::captureEnd();
    if (s_tied) {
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

/* The user's settings, for the end */
PA_COLD void open()
{
    s_mv    = OutputSeq::mv();
    s_ua    = OutputSeq::ua();
    s_sense = Sense::on();
    s_lim   = LimitMode::get();
    s_open  = true;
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
PA_COLD uint32_t topUa()   /* with room for the limit over it */
{
    const uint32_t a = OutputSeq::maxUa() / 1000u, b = Protect::overMa();
    return (a < b ? a : b) * 910u;
}

/* What the resistor may have, mV: 80 % of its power */
PA_COLD uint32_t powerMv()
{
    const uint64_t w  = (uint64_t)s_mW * s_mOhm / 5u * 4u;   /* (mV)^2 */
    const uint32_t v2 = w > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)w;
    uint32_t       v  = 0u;
    for (uint32_t b = 1u << 14; b != 0u; b >>= 1) {
        v += (v + b) * (v + b) <= v2 ? b : 0u;
    }
    return v;
}
PA_COLD bool hot(uint32_t mv, uint32_t ua) { return mv < CFG_VPRE_FLOOR_MV && (CFG_VPRE_FLOOR_MV + CFG_LDO_DROP_MIN_MV - mv) * (ua / 1000u) > CFG_CGUIDE_HEAT_MW * 1000u; }

/* The points with this load. false = not one */
PA_COLD bool plan()
{
    static PA_COLD_DATA const uint8_t  kPart[3][4] = {{50u, 100u}, {25u, 50u, 75u, 100u}, {65u}};
    static PA_COLD_DATA const uint8_t  kN[3]       = {2u, 4u, 1u};
    static PA_COLD_DATA const uint32_t kTop[3]     = {CFG_ZALL_LOW_UA, CFG_ZALL_MID_UA, 3000000u};
    Room &r = rm();
    memset(r.st, kTodo, sizeof(r.st));
    const uint32_t top = topMv(), volts = powerMv();
    bool           any = false;
    if (s_part == CalGuide::Lim) {
        s_n = 5u;
        for (uint8_t k = 0u; k < 5u; k++) {
            const uint32_t i = kLimUa[k], v = (uint32_t)part((int32_t)i, (int32_t)s_mOhm, 1000000);
            r.plan[k] = {v + v / 3u, i};
            r.st[k]   = i > topUa() ? kOverCurr : v > volts ? kOverPower : v + v / 3u > top ? kOverVolt : v < 100u || hot(v, i) ? kHot : kTodo;
            any       = any || r.st[k] == kTodo;
        }
        return any;
    }
    const uint8_t  q    = rng();
    const bool     high = q == 2u;
    const uint32_t mvL  = top < CFG_CGUIDE_LOAD_MV ? top : CFG_CGUIDE_LOAD_MV, mvR = volts < top ? volts : top;
    uint32_t       most = (uint32_t)(load() ? part((int32_t)s_mW, 1000000, (int32_t)mvL) : part((int32_t)mvR, 1000000, (int32_t)s_mOhm));   /* uA */
    most = topUa() < most ? topUa() : most;
    most = kTop[q] < most ? kTop[q] : most;
    s_n  = kN[(uint8_t)s_set];
    if (most < kTop[q] / 15u || (load() && mvL < 2000u)) {
        return false;
    }
    for (uint8_t k = 0u; k < s_n; k++) {
        uint32_t ask = most * 10u / (high ? 1000u : 1u) * kPart[(uint8_t)s_set][k];   /* nA, HIGH uA */
        uint32_t mv  = load() ? mvL : (uint32_t)part((int32_t)ask, (int32_t)s_mOhm, high ? 1000000 : 1000000000);
        if (q == 0u && mv > CFG_CGUIDE_JUMP_MV && mv < CFG_CCAL_JUMP_HI_MV + 100u) {   /* LOW's zero has its jump there */
            mv  = CFG_CGUIDE_JUMP_MV;
            ask = (uint32_t)part((int32_t)mv, 1000000000, (int32_t)s_mOhm);
        }
        any       = mv >= 100u && !(high && hot(mv, ask));
        r.plan[k] = {mv, ask};
        r.st[k]   = any ? kTodo : kHot;
    }
    return any;   /* the last one, the largest */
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
    s_i16 = s_was = s_uv16 = 0;
    s_prev.ok = s_dev = false;
    CalGuide::g_see = true;
    Ads1115::captureStart(1u);   /* board/Sense reads it only on a unit that was calibrated before */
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
    s_sure = INT32_MIN / 2;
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

/* The mean of this point so far, 2 s of it at least, else the one before */
PA_COLD Got means()
{
    if (msSince(s_m.ms) >= 2000u && s_m.n != 0u && s_m.nUv != 0u && Ads1115::meanN(Ads1115::Mean::Cal) > 200u) {
        return {(int32_t)(s_m.i / (int32_t)s_m.n), (int32_t)(s_m.uv / (int32_t)s_m.nUv), Cal::tapUv(1u, Ads1115::meanOutUv(Ads1115::Mean::Cal)), true};
    }
    return s_prev;
}

PA_COLD int32_t own(int32_t uv)
{
    const Own *o = s_own;
    return rng() != 0u || o[1].mv <= o[0].mv ? 0 : o[0].na + part(o[1].na - o[0].na, uv / 1000 - o[0].mv, o[1].mv - o[0].mv);
}

PA_COLD bool near(int32_t a, int32_t b, int32_t tol) { return a - b <= tol && b - a <= tol; }   /* together under 2^31 */

PA_COLD const char *odd(int32_t m, int32_t milli, int32_t u, int32_t tol)
{
    return near(m, u, tol) ? nullptr : m < 0 ? "negative" : near(milli, u, tol) || (m < 1000000 && near(m * 1000, u, tol)) ? "a thousand times off" : m <= u / 50 ? "nothing measured" : "too far off";
}

/* Against the points before it: volts on their straight line, amps in the same proportion. The first volts have no line yet: on a unit
 * that was calibrated before they are off by about the same as the point before */
PA_COLD bool sure(int32_t m, int32_t u)
{
    const Room &r = rm();
    const Pt   *a = nullptr, *b = nullptr;
    for (uint8_t k = 0u; k < s_k; k++) {
        if (r.st[k] == kTaken) {
            a = a == nullptr ? &r.p[k] : a;
            b = &r.p[k];
        }
    }
    const bool known = Cal::tapKnown();
    if (a == nullptr) {
        return amps() || !known || near(m, u, CFG_CGUIDE_SURE_UV + 2 * s_digit);
    }
    const int32_t x = b->u, e = b->m - x;
    if (amps()) {
        return near(m - u, part(e, u, x), u / 250);
    }
    const int32_t span = x - a->u;
    const bool    line = span >= (u - x) / 2;
    return !(line || known) || near(m - u, e + (line ? part(e - (a->m - a->u), u - x, span) : 0), CFG_CGUIDE_SURE_UV + (u - x) / (line ? 2000 : 300) + 2 * s_digit);
}

PA_COLD void taken()
{
    if (s_part == CalGuide::Volt && s_set != CalGuide::Set::Check && s_ties < 2u && rm().p[s_k].m > (s_ties == 0u ? 900000 : 10000000) && !SelfTest::running()) {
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
    Room         &r   = rm();
    const int32_t i   = live(), uv = liveUv(), half = (int32_t)OutputSeq::mv() * 500, ua = inUa() ? i : i / 1000;
    const bool    low = uv < half;
    if (s_ph == Ph::Test) {
        const int32_t want = load() ? 0 : part((int32_t)CFG_CGUIDE_TEST_MV, inUa() ? 1000000 : 1000000000, (int32_t)s_asked);
        Note          n    = Note::None;
        if (load()) {
            n = ua <= 5000 ? Note::None : low ? Note::Short : Note::LoadOn;
        } else if (low) {
            n = uv < 50000 || uv < ua / 2 ? Note::Short : Note::Strong;
        } else {
            n = i < want / 5 ? Note::NoLoad : i / 2 > want ? Note::Strong : Note::None;
            if (n == Note::None) {
                s_mOhm = (uint32_t)part(uv, inUa() ? 1000 : 1000000, i);
                n      = plan() ? n : Note::Weak;
            }
        }
        if (n != Note::None) {
            wire(n);
        } else if (amps() && !load()) {
            s_was = i;
            to(St::Test);
        } else {
            s_k = 0u;
            go();
        }
        return;
    }
    if ((s_ph == Ph::Base || s_part < CalGuide::Zero) && ua > (Cal::zeroKnown(Cal::Low) ? 5 : CFG_CCAL_OWN_NA / 1000) + uv / 500000) {   /* a meter of 0.5 MOhm is let pass */
        wire(low && ua > 20000 ? Note::Short : Note::LoadOn);
        return;
    }
    if (s_st != St::Run) {
        s_was = i;
        s_st  = St::Read;
        return;
    }
    const Got g = means();
    if (!g.ok) {
        return;
    }
    if (s_part == CalGuide::Fine) {
        Cal::fine(g.slow - g.uv, g.slow - Setpoints::outUv(Setpoints::vsetCode()));
    } else if (s_ph == Ph::Base) {
        s_own[s_k != 0u ? 1u : 0u] = {(int32_t)setMv(s_k), g.i};
    } else {
        r.p[s_k].u = g.i;
        r.p[s_k].m = (int32_t)kLimUa[s_k];
        r.st[s_k]  = g.uv / 900 < (int32_t)setMv(s_k) ? kTaken : kSkipped;   /* the limit has it, else the load let go */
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
    Ads1115::captureStart(1u);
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
    const int32_t  i   = live();
    if (s_st == St::Set) {   /* the electronic load */
        const int32_t want = (int32_t)rm().plan[s_k].ask;
        const bool    low  = liveUv() / 500 < (int32_t)setMv(s_k);
        s_note             = low ? Note::Strong : Note::None;
        if (low || !near(i, want, want / 10)) {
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
        const bool dev = !near(i, s_was, s_was / 50 + (inUa() ? 100 : 2000));
        if (dev != s_dev) {
            s_dev     = dev;
            s_note    = Note::None;
            s_prev.ok = false;
            mean0();
        } else if (dev && age >= 1000u) {   /* gone for good, or another one that stays */
            s_note = i < s_was / 10 ? Note::Open : Note::Moved;
            if (s_note == Note::Moved) {
                s_was = i;
                s_dev = false;
                mean0();
            }
        }
        if (dev) {
            return;
        }
    }
    if (age >= 5000u) {
        s_prev = means();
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

}  // namespace

void CalGuide::see(int32_t na, int32_t ua)
{
    const int32_t i = inUa() ? ua : na;
    s_m.i += i;
    s_m.n++;
    s_i16 += (i < 100000000 ? i : 100000000) - s_i16 / 16;
}
void CalGuide::seeUv(int32_t uv)
{
    s_m.uv += uv;
    s_m.nUv++;
    s_uv16 += uv - s_uv16 / 16;
}

void CalGuide::task()
{
    if (s_open || s_reload || s_block != 0u) {
        work();
    }
}

PA_COLD void CalGuide::touch() { s_cmdMs = millis(); }

PA_COLD bool CalGuide::volts() { return s_part < Low; }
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
    if ((p == Low || p == Lim) && milliOhm == 0u) {
        return "use a resistor";
    }
    const bool fresh = !s_open;
    if (fresh) {
        s_own[1].mv = 0;
    }
    s_part  = p;
    s_set   = s;
    s_mOhm  = s_asked = milliOhm;
    s_mW    = mW;
    s_k     = 0u;
    s_n     = 0u;
    bool any = CurCal::fits();
    if (p >= Low) {
        any = plan();
    } else if (p != Zero) {   /* the third point at least */
        s_n = p == Fine ? kFine : s == Set::Few ? 10u : s == Set::Many ? kMost : 5u;
        any = setMv(2u) <= topMv();
        for (uint8_t k = 0u; k < kMost; k++) {
            rm().st[k] = p == Volt && k < s_n && setMv(k) > topMv() ? kOverVolt : kTodo;
        }
    }
    if (!any) {   /* the unit is not taken for it */
        s_st = St::Idle;
        if (!fresh) {
            off();
        }
        return "limits too low";
    }
    if (fresh) {
        open();
        s_limGot = 0u;
        s_c      = {};
        memset(s_g, 0, sizeof(s_g));
        memset(s_own, 0, sizeof(s_own));
        (void)Sense::enable(false);
        LimitMode::set({LimitLogic::Hold, s_lim.ms});
        Cal::refClear();
        ZeroSweep::yield();
    }
    s_based = p != Low || (s == Set::Check && s_own[1].mv != 0);
    s_digit = 0;
    s_ties  = 0u;
    wire(p < Low || !s_based ? Note::Off : Note::On);
    return nullptr;
}

PA_COLD const char *CalGuide::next()
{
    if (s_st != St::Wire) {   /* in Test only the meter's value leads on: swapped leads and a blown fuse show there */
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
    if (s_st != St::Read) {
        return "not still yet";
    }
    s_prev.ok = false;
    mean0();
    return nullptr;
}

PA_COLD const char *CalGuide::value(int64_t m, int32_t mUv, bool haveUv, int32_t digitUv)
{
    Got g = {live(), liveUv(), liveUv(), true};
    if (s_st == St::Read) {
        g = means();
    }
    if ((s_st != St::Read && s_st != St::Test) || s_dev || !g.ok) {
        return "not still yet";
    }
    if (haveUv && !near(mUv, g.slow, g.slow / 33 + 50000)) {
        return mUv < 0 ? "negative" : "volts too far off";
    }
    static PA_COLD_DATA const uint16_t kTol[3] = {3000u, 50000u, 5000u};
    Room         &r   = rm();
    const int32_t u   = amps() ? g.i - own(g.slow) : g.slow;
    const int64_t w   = amps() && inUa() ? m / 1000 : m;
    const int32_t v   = w > 2000000000 ? 2000000000 : w < -2000000000 ? -2000000000 : (int32_t)w;
    const char   *no  = odd(v, (int32_t)(w / 1000), u, amps() ? u / (s_st == St::Test ? 20 : 33) + kTol[rng()] : u / 50 + 30000);
    if (no != nullptr) {
        return no;
    }
    if (s_st == St::Test) {
        s_k = 0u;
        go();
        return nullptr;
    }
    s_digit = digitUv > s_digit ? digitUv : s_digit;
    if (!near(v, s_sure, amps() ? u / 1000 : 1000 + 2 * s_digit) && !sure(v, u)) {
        s_sure = v;
        return "sure?";
    }
    r.p[s_k]  = {v, u, amps() ? (haveUv ? mUv : 0) : g.uv, Setpoints::outUv(Setpoints::vsetCode())};
    r.st[s_k] = kTaken;
    taken();
    return nullptr;
}

PA_COLD const char *CalGuide::skip()
{
    if (s_ph != Ph::Points || (s_st != St::Read && s_st != St::Set && s_st != St::Move)) {   /* never round the test of the wires */
        return "no point";
    }
    rm().st[s_k] = kSkipped;
    s_k++;
    go();
    return nullptr;
}

PA_COLD const char *CalGuide::back()
{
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
            s_c0                = low ? p.m - x - CalMath::corrAt(s_c, x) : 0;
            Cal::bend((Cal::Volts)w, s_c, low ? x : 0, s_c0);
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
    if (s_st != St::Idle) {
        return "a part still runs";
    }
    if (!Cal::unsaved() || s_reload) {
        return "nothing to save";
    }
    if (!s_open) {   /* a calibration read back from the PC */
        open();
    }
    const char *no = Cal::guideSave(s_note == Note::Restored ? 0u : date);   /* one put back keeps its own date */
    if (no == nullptr) {
        to(St::Save);
    }
    return no;
}

/* One block of the calibration from the PC, in order. The output stays off; a wrong end brings the stored one back */
PA_COLD const char *CalGuide::dataIn(uint16_t n, const char *hex)
{
    if (s_st != St::Idle || s_reload || Cal::saveBusy() || OutputSeq::state() != OutputSeq::St::Off || CurCal::runs()) {
        return "busy";
    }
    if (n != 1u && n != s_block + 1u) {
        return "order";
    }
    s_block     = n;
    uint32_t at = (n - 1u) * CFG_CGUIDE_BLOCK;
    static PA_COLD_DATA const char kHex[] = "0123456789ABCDEF";
    for (; *hex != '\0'; at++, hex += 2) {
        const char    *h = strchr(kHex, hex[0]), *l = strchr(kHex, hex[1]);
        uint8_t *const b = Cal::image(at);
        if (h == nullptr || l == nullptr || *l == '\0' || b == nullptr) {
            abort();
            return "damaged";
        }
        const uint8_t v = (uint8_t)((h - kHex) << 4 | (l - kHex));
        if (at < Cal::kImageTag && *b != v) {
            abort();
            return "other firmware";
        }
        *b = v;
    }
    return nullptr;
}

PA_COLD const char *CalGuide::dataEnd(bool whole, bool right)
{
    const char *no = s_block == 0u ? "order" : !whole ? "other firmware" : !right ? "damaged" : nullptr;
    if (no == nullptr) {
        Cal::imageIn();
        s_note  = Note::Restored;
        s_block = 0u;
    }
    return no;   /* refused: abort() is next */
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
    const bool on = g_see, pts = on && s_ph != Ph::Base && s_ph != Ph::Test;
    n = {s_st, s_part, s_note, inUa(), 0, s_n, 0, 0, 0, on ? liveUv() : 0, on ? live() : 0, 0, 0, Cal::unsaved()};
    const Room &r = rm();
    for (uint8_t k = 0u; k < s_n && k < kMost && s_st != St::Idle && s_part != Zero; k++) {
        n.out += r.st[k] >= kOverVolt;
    }
    uint32_t ms = 0u;
    if (on) {
        n.setMv = (int32_t)OutputSeq::mv();
        if (pts) {
            n.k   = s_k + 1;
            n.ask = s_part > Zero ? (int32_t)r.plan[s_k].ask : 0;
        }
        if (s_st == St::Read || s_st == St::Test) {
            n.still = (int32_t)((msSince(s_m.ms) + (s_prev.ok ? 5000u : 0u)) / 1000u);
        } else {
            const uint32_t t = msSince(s_ms), all = s_waitMs + 2000u;
            ms = (all > t ? all - t : 1000u) + (s_part == Fine ? (uint32_t)(s_n - s_k) * (CFG_CGUIDE_FINE_MS + 2200u) : 0u);
        }
    } else if (s_st == St::Run) {
        CurCal::Now c;
        CurCal::now(c);
        ms = c.leftS * 1000u;
    }
    n.left = (int32_t)(ms / 1000u);
}

PA_COLD bool CalGuide::point(uint8_t n, Point &q)
{
    const uint8_t k = (uint8_t)(n - 1u);
    if (k >= s_n || s_part == Fine || s_part == Zero) {
        return false;
    }
    const Room &r     = rm();
    const Pt   &p     = r.p[k];
    const bool  volts = s_part == Volt;
    q = {inUa(), r.st[k], (int32_t)setMv(k), volts ? 0 : (int32_t)r.plan[k].ask, 0, 0, 0, 0};
    if (q.st == kTaken) {
        q.m   = p.m;
        q.was = p.u;
        if (s_part != Lim) {
            const int32_t c = volts ? CalMath::corrAt(s_c, p.u) : part(p.u, s_g[rng()], 1 << 24);
            q.mUv = volts ? 0 : p.f;
            q.is  = s_set == Set::Check ? p.u : s_st == St::Idle ? p.u + c + (volts && k == 0u ? s_c0 : 0) : 0;
            q.was -= s_set == Set::Check ? c : 0;
        }
    }
    return true;
}
