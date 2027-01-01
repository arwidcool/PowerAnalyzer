#include "board/CurCal.h"

#include "board/Cal.h"
#include "board/CalGuide.h"
#include "board/CapModel.h"
#include "board/ChargePump.h"
#include "board/OutCurrent.h"
#include "board/OutputSeq.h"
#include "board/Ovp.h"
#include "board/Relay.h"
#include "board/SourceMode.h"
#include "board/ZeroSweep.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

int32_t CurCal::g_room[2u * CFG_CAL_ZL_MAX];

namespace {

enum class Step : uint8_t { None, Off, Sweep, On, Move, Read, Down, Save };

Step        s_step;
CurCal::St  s_st;
uint32_t    s_ms;                       /* start of the step */
uint32_t    s_mv, s_ua;                 /* the user's, put back */
uint32_t    s_sweeps;
uint16_t    s_k, s_first, s_n;          /* points of the table */
uint8_t     s_r;
int64_t     s_sum;
uint32_t    s_cnt;
bool        s_over;
bool        s_keep;                     /* saved at the end */
bool        s_blank;                    /* no table for LOW yet: a new board. What it reads is its table, MID and HIGH go against 0 */
int16_t     s_new[CFG_CAL_ZL_MAX];      /* that table, as Cal keeps it */
bool        s_checked;                  /* the look at the output before the sweep is done */
int32_t     s_low;                      /* LOW at this point */
int32_t    *const s_d[2] = {CurCal::g_room, CurCal::g_room + CFG_CAL_ZL_MAX};   /* MID and HIGH less LOW, nA */
int32_t     s_was[3], s_off[3], s_load;
const char *s_why = "";

PA_COLD void to(Step s)
{
    s_step = s;
    s_ms   = millis();
}

PA_COLD void read(uint8_t r)
{
    static const ChargePump::Range kR[3] = {ChargePump::Range::Low, ChargePump::Range::Mid, ChargePump::Range::High};
    s_r    = r;
    s_sum  = 0;
    s_cnt  = 0u;
    s_over = false;
    ChargePump::lend(kR[r]);
    to(Step::Read);
}

/* The output off, the user's settings back. */
PA_COLD void end(CurCal::St st, const char *why)
{
    ChargePump::giveBack();
    OutputSeq::off();
    (void)OutputSeq::setMv(s_mv);
    (void)OutputSeq::setUa(s_ua);   /* 0, never set: not our 50 mA */
    s_step = Step::None;
    s_st   = st;
    s_why  = why;
    Debug::printf("\r\n  current calibration: %s\r\n", why);
}

PA_COLD void point()
{
    const uint16_t *mv;
    (void)Cal::zeroPoints(mv);
    if (const char *no = OutputSeq::setMv(mv[s_k])) {
        end(CurCal::St::Stopped, no);
        return;
    }
    to(Step::Move);
}

/* the table, all at once */
PA_COLD void commit()
{
    const uint16_t *mv;
    const uint16_t  n = Cal::zeroPoints(mv);
    for (uint8_t r = 1u; r < 3u; r++) {
        const int32_t *d = s_d[r - 1u];
        for (uint16_t k = s_first; k < s_n; k++) {
            const int32_t o = Cal::levelNa(r) - s_was[r] + d[k - s_first], m = o < 0 ? -o : o;
            s_off[r]        = m > s_off[r] ? m : s_off[r];
        }
        for (uint16_t k = 0u; k < n; k++) {
            Cal::zeroTable(r, k, CurCal::smooth(mv + s_first, d, s_n - s_first, mv[k]));
        }
    }
    for (uint16_t k = s_first; s_blank && k < s_n; k++) {   /* all at once: a point read beside a table half full would be off by part of its neighbour */
        Cal::zeroTable(Cal::Low, k, s_new[k] * CFG_CAL_ZL_UNIT_NA);
    }
    const int32_t l = Cal::levelNa(0u) - s_was[0];
    s_off[0]        = l < 0 ? -l : l;
}

}  // namespace

PA_COLD int32_t CurCal::smooth(const uint16_t *mv, const int32_t *na, uint16_t n, uint32_t at)
{
    const auto jump = [](uint32_t v) { return v > CFG_CCAL_JUMP_LO_MV && v < CFG_CCAL_JUMP_HI_MV; };
    const bool high = at > (CFG_CCAL_JUMP_LO_MV + CFG_CCAL_JUMP_HI_MV) / 2u;
    int64_t    sv = 0, sd = 0;
    int32_t    c = 0;
    uint32_t   lo = 0xFFFFFFFFu, hi = 0u;
    for (uint16_t k = 0u; k < n; k++) {   /* the ends of this side: past them the last value holds */
        if (!jump(mv[k]) && (mv[k] > CFG_CCAL_JUMP_HI_MV - 1u) == high) {
            lo = mv[k] < lo ? mv[k] : lo;
            hi = mv[k] > hi ? mv[k] : hi;
        }
    }
    if (hi == 0u) {
        return 0;
    }
    const uint32_t v = at < lo ? lo : at > hi ? hi : at;
    const auto     in = [&](uint16_t k) {
        const uint32_t d = mv[k] > v ? mv[k] - v : v - mv[k];
        return d <= CFG_CCAL_WIDE_MV && !jump(mv[k]) && (mv[k] > CFG_CCAL_JUMP_HI_MV - 1u) == high;
    };
    for (uint16_t k = 0u; k < n; k++) {
        if (in(k)) {
            sv += mv[k];
            sd += na[k];
            c++;
        }
    }
    if (c == 0) {
        return 0;
    }
    const int64_t mvM = sv / c, naM = sd / c;
    int64_t       xx = 0, xy = 0;
    for (uint16_t k = 0u; k < n; k++) {
        if (in(k)) {
            const int64_t x = (int64_t)mv[k] - mvM;
            xx += x * x;
            xy += x * ((int64_t)na[k] - naM);
        }
    }
    return (int32_t)(naM + (c < 3 || xx == 0 ? 0 : xy * ((int64_t)v - mvM) / xx));
}

PA_COLD const char *CurCal::start(bool keep)
{
    if (s_step != Step::None || (keep && CalGuide::busy())) {
        return "already running";
    }
    s_keep = keep;
    s_blank = !Cal::zeroKnown(Cal::Low);
    if (SourceMode::active()) {
        return "battery or sequence on";
    }
    if (!fits()) {
        return "limits too low";
    }
    const uint16_t *mv;
    s_n = Cal::zeroPoints(mv);
    while (s_n != 0u && (mv[s_n - 1u] > OutputSeq::maxMv() || mv[s_n - 1u] > CFG_VOUT_MAX_MV)) {
        s_n--;
    }
    for (s_first = 0u; s_first < s_n && mv[s_first] < CFG_CCAL_MIN_MV; s_first++) {
    }
    if (s_n < s_first + 10u) {
        return "no zero table";
    }
    s_mv = OutputSeq::mv();
    s_ua = OutputSeq::ua();
    for (uint8_t r = 0u; r < 3u; r++) {
        s_was[r] = Cal::levelNa(r);
        s_off[r] = 0;
    }
    s_load    = 0;
    s_checked = false;
    s_sweeps = 0u;
    Cal::refClear();
    if (OutputSeq::state() != OutputSeq::St::Off) {
        OutputSeq::off();
    }
    ZeroSweep::yield();
    s_st = St::Run;
    to(Step::Off);
    return nullptr;
}

PA_COLD void CurCal::stop()
{
    if (CalGuide::busy()) {
        CalGuide::abort();
    } else {
        halt();
    }
}

PA_COLD void CurCal::halt()
{
    if (s_step == Step::None || s_step == Step::Save) {
        return;
    }
    if (s_step == Step::Sweep) {
        ZeroSweep::yield();
    }
    end(St::Stopped, "stopped");
}

/* It goes up to the voltage ceiling: under the over-voltage limit of the user */
bool CurCal::fits() { return OutputSeq::maxMv() + CFG_CGUIDE_OVP_MV <= Ovp::limitMv(); }
bool CurCal::runs() { return s_step != Step::None; }
bool CurCal::busy() { return s_step != Step::None || CalGuide::busy(); }
bool CurCal::posts() { return s_step >= Step::On && s_step <= Step::Down; }

PA_COLD void CurCal::now(Now &n)
{
    const uint32_t pts = s_n > s_first ? s_n - s_first : 1u;
    uint32_t       left;   /* ms */
    switch (s_step) {
    case Step::Off:   left = CFG_CCAL_SWEEP_MS + pts * CFG_CCAL_POINT_MS; n.part = 0u; break;
    case Step::Sweep: left = (100u - ZeroSweep::percent()) * (CFG_CCAL_SWEEP_MS / 100u) + pts * CFG_CCAL_POINT_MS; n.part = 0u; break;
    case Step::On:
    case Step::Move:
    case Step::Read:
        left   = (s_checked ? s_n - s_k : pts) * CFG_CCAL_POINT_MS + (s_checked ? 0u : CFG_CCAL_SWEEP_MS);
        n.part = s_checked ? 1u : 0u;
        break;
    default:          left = 1000u; n.part = 2u; break;
    }
    const uint32_t all = CFG_CCAL_SWEEP_MS + pts * CFG_CCAL_POINT_MS + 1000u;
    n.st    = s_st;
    n.leftS = s_step == Step::None ? 0u : (uint16_t)(left / 1000u);
    n.pct   = s_step == Step::None ? (s_st == St::Done ? 100u : 0u) : (uint8_t)(100u - left / (all / 100u + 1u));
    for (uint8_t r = 0u; r < 3u; r++) {
        n.offNa[r] = s_off[r];
    }
    n.loadNa = s_load;
}

void CurCal::see(uint8_t r, int32_t na)
{
    if (s_step != Step::Read || msSince(s_ms) < CFG_ZALL_SKIP_MS) {
        return;
    }
    if (r != s_r) {   /* over the end of the range: something draws */
        s_over = true;
        s_low  = r > s_r ? na : s_low;
        return;
    }
    s_sum += na;
    s_cnt++;
}

PA_COLD static void calStep();

void CurCal::task()
{
    if (s_step != Step::None) {
        calStep();
    }
}

/* Only while the user calibrates: from flash */
PA_COLD static void calStep()
{
    using St = CurCal::St;
    static constexpr uint16_t kMs[3] = {CFG_CCAL_LOW_MS, CFG_CCAL_MID_MS, CFG_CCAL_HIGH_MS};
    const uint32_t t = msSince(s_ms);
    switch (s_step) {
    case Step::Off:
        if (OutputSeq::state() != OutputSeq::St::Off || Relay::discharging() || t < 1500u) {
            if (t > 20000u) {
                end(St::Stopped, "output does not go off");
            }
        } else if (!s_checked) {
            (void)OutputSeq::setUa(CFG_CCAL_ISET_UA);
            const char *no = OutputSeq::setMv(CFG_CCAL_CHECK_MV);
            no             = no != nullptr ? no : OutputSeq::on();
            if (no != nullptr) {
                end(St::Stopped, no);
                return;
            }
            to(Step::On);
        } else {
            s_sweeps = ZeroSweep::count();
            ZeroSweep::request();
            to(Step::Sweep);
        }
        break;
    case Step::Sweep:
        if (ZeroSweep::count() != s_sweeps && !ZeroSweep::running()) {
            s_k = s_first;
            (void)OutputSeq::setUa(CFG_CCAL_ISET_UA);
            point();
            if (s_step != Step::Move) {
                return;
            }
            if (const char *no = OutputSeq::on()) {
                end(St::Stopped, no);
                return;
            }
            to(Step::On);
        } else if (t > CFG_CCAL_SWEEP_MS * 2u) {
            end(St::Stopped, "zero sweep did not end");
        }
        break;
    case Step::On:
        if (OutputSeq::state() == OutputSeq::St::On && OutputSeq::settled()) {
            to(Step::Move);
        } else if (!s_checked && t > 4000u && OutputSeq::state() == OutputSeq::St::On) {   /* more than 50 mA: at the limit, never settled */
            uint32_t seq;
            s_load = (int32_t)OutCurrent::ua(seq) * 1000;
            end(St::Load, "something is connected");
            return;
        } else if (OutputSeq::state() == OutputSeq::St::Off || t > 15000u) {
            end(St::Stopped, "output did not come on");
        }
        break;
    case Step::Move:
        if (OutputSeq::state() != OutputSeq::St::On) {
            end(St::Stopped, "turned off by a protection");
        } else if (t > CFG_CCAL_SETTLE_MS && OutputSeq::settled()) {
            read(0u);
        } else if (t > 10000u) {
            end(St::Stopped, "output not settled");
        }
        break;
    case Step::Read: {
        if (OutputSeq::state() != OutputSeq::St::On) {
            end(St::Stopped, "turned off by a protection");
            return;
        }
        if (t < (uint32_t)CFG_ZALL_SKIP_MS + kMs[s_r]) {
            return;
        }
        const int32_t v = s_cnt != 0u ? (int32_t)(s_sum / (int64_t)s_cnt) : 0;
        if (s_r == 0u) {
            if (!s_over) {
                s_low = v;
            }
            const uint16_t *mv;
            (void)Cal::zeroPoints(mv);
            const int32_t most = s_blank ? CFG_CCAL_OWN_NA : CFG_CCAL_LOAD_NA + (int32_t)(s_checked ? mv[s_k] : CFG_CCAL_CHECK_MV) * CFG_CCAL_LOAD_NA_V / 1000;
            if (s_over || s_low > most || s_low < -most) {
                s_load = s_low;
                end(St::Load, "something is connected");
                return;
            }
            if (!s_checked) {
                s_checked = true;
                ChargePump::giveBack();
                OutputSeq::off();
                to(Step::Off);
                return;
            }
            if (s_blank) {
                s_new[s_k] = (int16_t)(s_low / CFG_CAL_ZL_UNIT_NA);
                s_low      = 0;
            }
        } else if (s_over || s_cnt < kMs[s_r] / 2u) {
            end(St::Stopped, "no reading");
            return;
        } else {
            s_d[s_r - 1u][s_k - s_first] = v - s_low;
        }
        if (s_r < 2u) {
            read((uint8_t)(s_r + 1u));
        } else if (++s_k < s_n) {
            point();
        } else {
            ChargePump::giveBack();
            OutputSeq::off();
            to(Step::Down);
        }
        break;
    }
    case Step::Down:
        commit();
        if (!s_keep) {
            end(St::Done, "done");
            return;
        }
        if (const char *no = Cal::guideSave(0u)) {
            end(St::Stopped, no);
            return;
        }
        to(Step::Save);
        break;
    case Step::Save:
        if (!Cal::saveBusy() && t > 200u) {
            end(St::Done, "done, saved");
        }
        break;
    default:
        break;
    }
}

