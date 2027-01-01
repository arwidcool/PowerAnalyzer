#include "board/Sense.h"

#include "board/Ads1115.h"
#include "board/Cal.h"
#include "board/DriftFit.h"
#include "board/LeadFix.h"
#include "board/CalMath.h"
#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/ProtectLogic.h"
#include "board/Relay.h"
#include "board/Retain.h"
#include "board/ScpiBoard.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_faults.h"
#include "pa_age.h"
#include "pa_cold.h"

namespace {

using Ads1115::Mean;

constexpr int32_t  kSatUv    = (int32_t)((uint64_t)CFG_SENSE_SAT_CODE * CFG_ADS_FSR_UV(CFG_ADS_PGA_AIN0) / 32768u);
constexpr int32_t  kCodeUv   = (int32_t)((uint64_t)CFG_VREF_UV * 1000000u / CFG_CV_GAIN_PPM >> CFG_DAC8551_BITS);   /* one VSET code at OUT+ */
constexpr int32_t  kMaxLocal  = (int32_t)(CFG_VTRIM_MAX_MV * 1000) / kCodeUv;
constexpr int32_t  kMaxRemote = (int32_t)(CFG_SENSE_MAX_DROP_MV * 1000u) / kCodeUv;

bool     s_ask;           /* 'sense 1' */
bool     s_remote;        /* SENSE_DIV is the reading now */
bool     s_bad;           /* leads refused: OUT_DIV until the retry */
uint8_t  s_why;           /* FAULT_SENSE arg of the last fallback */
DriftFit s_fit;           /* learned drift, for the next setpoint */
int32_t  s_outUv;         /* last mean */
uint32_t s_goalMv;
uint32_t s_means, s_epoch;
int32_t  s_retMv;
bool     s_open;          /* SENSE- floats: the leads are not on. Remote sense then does nothing (owner 12-30) */
bool     s_haveLead;
uint32_t s_lostBase;
uint32_t s_changeMs;      /* last VSET change: samples count from CFG_ADS_SETTLE_MS after it */
uint32_t s_fallMs;
uint32_t s_dropMs;
uint32_t s_steps;
uint32_t s_falls;
bool     s_scanBusy;
bool     s_locked;        /* nudged once for this set voltage: kept until OUT+ has really moved */
uint32_t s_need = CFG_VTRIM_N, s_wait = CFG_VTRIM_FIRST_MS;   /* plan() */
uint32_t s_firstMs;       /* settling time of the tap for the last step */
int32_t       s_creepUv;            /* what OUT+ will still creep after the nudge */
uint8_t  s_offRow;        /* means outside the release band in a row */
int32_t  s_farSum;        /* remote, locked: errors of the last means */
uint8_t  s_farN;
bool     s_farOut;        /* the last one was clearly outside the band */
LeadFix  s_lead;
Agree    s_agree;
uint8_t  s_quick;         /* ms to settle before a quick correction, 0 = none asked for */
bool     s_leadMove;      /* a small step for the wires is on its way: SENSE+ stays where it is */

void changed()
{
    s_changeMs = millis();
    s_epoch++;
    s_farSum = 0;
    s_farN   = 0u;
    Ads1115::meanReset(Mean::Loop);
}

void setTrim(int32_t codes)
{
    if (codes != Setpoints::vsetTrimNow()) {
        Setpoints::vsetTrim(codes);
        changed();
    }
}

PA_COLD int32_t keptCodes(uint32_t goalMv)   /* once per set voltage */
{
    const int32_t uv = s_fit.uv(goalMv);
    return (uv + (uv < 0 ? -kCodeUv / 2 : kCodeUv / 2)) / kCodeUv;
}

PA_COLD void learn(int32_t needUv)   /* once per nudge */
{
    if (s_goalMv >= CFG_VTRIM_LEARN_MV) {
        s_fit.learn(s_goalMv, needUv);
        Retain::fitKeep(Retain::kSet, s_fit);
    }
}

PA_COLD void newGoal(uint32_t goal, bool remote);

PA_COLD void fall(uint8_t why)
{
    s_falls++;
    s_why = why;
    Fault::raise(FAULT_SENSE, why, faultRuntimeSeverity(FAULT_SENSE));
    Debug::print("\r\n  SENSE off (");
    Debug::print(why == 1u ? "leads off" : why == 2u ? "ADS lost" : "full scale");
    Debug::print(")\r\n");
    s_bad    = true;
    s_lead   = LeadFix{};
    s_fallMs = millis();
    newGoal(s_goalMv, false);                            /* settle and one nudge on OUT+, as after a new set voltage */
}

PA_COLD void onScan(bool ok, void *)
{
    s_scanBusy = false;
    if (!ok) {
        return;
    }
    s_retMv    = Ads1115::uv(2) / 1000;
    s_open     = s_retMv > CFG_SENSE_OPEN_MV;
    s_haveLead = true;
}

PA_COLD void cmdSense(uint8_t argc, char **argv)
{
    if (argc >= 2 && (argv[1][0] == '0' || argv[1][0] == '1')) {
        if (!Sense::enable(argv[1][0] == '1')) {
            Debug::print("  ADS down\r\n");
            return;
        }
    }
    char a[14], b[14], c[14], d[14];
    Debug::printf("  sense %s  reads %s V  set %s  trim %s mV  kept %ld uV %ld ppm", s_remote ? "remote" : s_open ? "off, no leads" : s_ask ? "waits" : "local",
                  Debug::fixed(a, sizeof(a), s_outUv, 6), Debug::fixed(b, sizeof(b), (int32_t)s_goalMv, 3),
                  Debug::fixed(c, sizeof(c), Setpoints::vsetTrimNow() * kCodeUv, 3), (long)s_fit.offUv(), (long)s_fit.ppm());
    if (s_haveLead) {
        Debug::printf("  drop %s V  return %s V", Debug::fixed(a, sizeof(a), ScpiBoard::dropUv() + s_lead.now, 6),
                      Debug::fixed(d, sizeof(d), s_retMv, 3));
    }
    if (s_lead.r != 0) {
        Debug::printf("  wires %ld uR", (long)(((int64_t)s_lead.r * 1000000000) >> 30));
    }
    Debug::printf("  steps %lu  falls %lu  fast %ld uV\r\n", (unsigned long)s_steps, (unsigned long)s_falls, (long)ScpiBoard::fixAt(s_goalMv * 1000u));
    if (const int32_t miss = ScpiBoard::fixMiss()) {
        Debug::printf("  redo cal lt: %ld uV\r\n", (long)miss);
    }
}

}  // namespace

PA_COLD void Sense::begin() { Retain::fitBack(Retain::kSet, s_fit); }

PA_COLD bool Sense::enable(bool on)
{
    if (on && !Ads1115::up()) {
        return false;
    }
    if (on != s_ask) {
        s_ask = on;
        s_bad = false;
        s_haveLead = s_open = false;                     /* looked at before it acts */
        s_lead     = LeadFix{};
        if (!on && s_remote) {
            newGoal(s_goalMv, false);                    /* task() sees no change after this: the nudge starts here (owner 12-30) */
        }
    }
    return true;
}

bool Sense::on() { return s_ask; }

/* the current loop has the output: OUT+ is under the setpoint on purpose */
bool Sense::limiting()
{
    uint32_t       ma;
    const uint32_t lim = Setpoints::limitMa();
    return OutCurrent::avgMa(ma, 50u) && ma != 0u && ma + lim / CFG_VTRIM_CC_DIV >= lim;
}

bool    Sense::remote() { return s_remote; }
bool    Sense::open() { return s_open; }
void    Sense::feed(int32_t ik) { s_lead.feed(ik); }
int32_t Sense::leadUv() { return s_remote ? s_lead.now : 0; }
bool Sense::slowUv(int32_t &uv, uint32_t &means, uint32_t &epoch)
{
    uv    = s_outUv;
    means = s_means;
    epoch = s_epoch;
    return (s_remote || s_goalMv >= CFG_FAST_DRIFT_MIN_MV) && Ads1115::meanN(Mean::Loop) != 0u;   /* the fast sum covers the same time */
}

/* Readings behind the next correction, and what has to settle before them. Once per mean, step or set voltage */
PA_COLD static void plan()
{
    s_need = s_quick != 0u ? CFG_SENSE_QUICK_N
             : s_remote   ? (s_locked ? CFG_VTRIM_REMOTE_N : CFG_VTRIM_REMOTE_FAST_N)
                          : (s_locked ? CFG_VTRIM_HOLD_N : CFG_VTRIM_N);
    s_wait = s_quick != 0u ? s_quick : s_remote ? CFG_ADS_SETTLE_MS : s_firstMs;
}

namespace {
PA_COLD void newGoal(uint32_t goal, bool remote)
{
    const int32_t d = (int32_t)goal - (int32_t)s_goalMv, c = d > CFG_VTRIM_CREEP_MV ? CFG_VTRIM_CREEP_MV : d < -CFG_VTRIM_CREEP_MV ? -CFG_VTRIM_CREEP_MV : d;
    s_creepUv = s_goalMv == 0u ? 0 : c * CFG_VTRIM_CREEP_UV / CFG_VTRIM_CREEP_MV;   /* none after OUTP ON [V] 26.704 */
    s_firstMs = CFG_VTRIM_FIRST_MS + (goal > s_goalMv ? goal - s_goalMv : s_goalMv - goal) * CFG_VTRIM_FIRST_MS_PER_V / 1000u;
    s_goalMv  = goal;
    s_remote  = remote;
    s_quick    = remote && !s_remote && goal == s_goalMv ? CFG_SENSE_QUICK_ON_MS : 0u;
    s_lead.ref  = s_lead.i;
    s_lead.span = false;
    s_lead.set = remote ? s_lead.out / kCodeUv * kCodeUv : 0;
    setTrim(keptCodes(goal) + s_lead.set / kCodeUv);
    changed();
    s_locked = false;
    s_offRow = 0u;
    plan();
}
}  // namespace

/* No raise into the OVP limit, or past what the wires may drop */
PA_COLD static int32_t roomFor(int32_t next, uint32_t goal)
{
    const int32_t most = s_remote ? kMaxRemote : kMaxLocal;
    next               = next > most ? most : (next < -most ? -most : next);
    const int32_t trim = Setpoints::vsetTrimNow();
    uint32_t      outMv;
    if (s_remote && next > trim) {
        const int32_t top = (int32_t)Ovp::limitMv() - (int32_t)CFG_SENSE_OVP_GUARD_MV;
        const int32_t dac = 65535 - (int32_t)Setpoints::vsetUserCode();
        next = next > dac ? (dac > trim ? dac : trim) : next;   /* past its top OUT+ stays under what was asked for: taken for a sag, and never
                                                                 * brought down again when the load let go, 0.56 V over at 15 V */
        if ((int32_t)goal + next * kCodeUv / 1000 > top || (Ovp::outMv(outMv, 50u) && (int32_t)outMv > top)) {
            return trim;
        }
    }
    return next;
}

/* New mean current: the output follows the drop of the wires */
PA_COLD static void follow(uint32_t goal)
{
    if (s_lead.stepped()) {
        s_quick     = CFG_SENSE_QUICK_LOAD_MS;
        s_lead.span = false;
        changed();
        plan();
        return;
    }
    const int32_t trim = Setpoints::vsetTrimNow();
    const int32_t d    = roomFor(trim + s_lead.codes(kCodeUv), goal) - trim;
    if (d == 0) {
        return;
    }
    s_lead.set += d * kCodeUv;
    if (d >= CFG_LEAD_BIG_CODES || d <= -CFG_LEAD_BIG_CODES) {
        setTrim(trim + d);
        s_quick     = CFG_SENSE_QUICK_LOAD_MS;   /* looked at once more right away */
        s_lead.span = false;
        plan();
    } else {
        Setpoints::vsetTrim(trim + d);
        s_leadMove = true;
    }
}

/* A slow mean is complete: every CFG_VTRIM_HOLD_N readings of the ADS1115 */
PA_COLD static void correctNow(uint32_t goal, uint8_t ch)
{
    int32_t       err  = Cal::tapUv(ch, Ads1115::meanOutUv(Mean::Loop)) - (int32_t)goal * 1000;
    const bool    full = Ads1115::rawUv(ch) >= kSatUv;
    Ads1115::meanReset(Mean::Loop);
    s_outUv = err + (int32_t)goal * 1000;
    s_means++;
    const int32_t trim = Setpoints::vsetTrimNow();
    uint32_t      outMv;
    const bool    haveOut = Ovp::outMv(outMv, 50u);
    if (haveOut && (int32_t)outMv > (int32_t)goal + trim * kCodeUv / 1000 + (int32_t)CFG_OVP_MARGIN_MV) {
        return;                                          /* S11: the DUT side holds OUT+ up: not a lead fault, no trim */
    }
    if ((haveOut && (int32_t)outMv < (int32_t)goal + trim * kCodeUv / 1000 - CFG_SENSE_SAG_MV) || ScpiBoard::outMoved()) {
        return;                                          /* a device draws its surge: a limit has the output. Without sense leads too: the nudge took
                                                          * the dip for the voltage, 3.528 V stood at 3.5 V set [V] 12-29 */
    }
    const int32_t lim = s_remote ? (int32_t)CFG_SENSE_MAX_DROP_MV * 1000 : CFG_VTRIM_MAX_MV * 1000;
    if (full || err > lim || err < -lim || (s_remote && err < (int32_t)goal * -950)) {   /* nothing of it at SENSE+: the leads are the wrong way round. Went 1 V over at a low voltage */
        if (s_remote) {
            fall(full ? 3u : 1u);
        }
        return;
    }
    s_quick = 0u;
    if (s_remote) {
        s_lead.look();
        if (ScpiBoard::dropFits()) {   /* kept from another load it made the wires 10 times as long, and OUT+ went 0.9 V over */
            ScpiBoard::dropMoved(s_lead.learn(ScpiBoard::dropUv()));
        }
    }
    if (s_remote && (err >= CFG_VTRIM_RELEASE_UV || err <= -CFG_VTRIM_RELEASE_UV)) {
        s_locked = false;                                /* short means from here on */
    }
    if (s_remote && !s_agree.ok(err) && !s_lead.steady && (err >= CFG_VTRIM_RELEASE_UV || err <= -CFG_VTRIM_RELEASE_UV)) {
        return;
    }
    if (s_locked) {
        if (err < CFG_VTRIM_RELEASE_UV && err > -CFG_VTRIM_RELEASE_UV) {
            s_offRow = 0u;
            if (!s_remote) {
                return;                                  /* keep it */
            }
            const bool out = err < -CFG_VTRIM_REMOTE_OUT_UV || err > 2 * CFG_VTRIM_AIM_UV + CFG_VTRIM_REMOTE_OUT_UV;
            s_farSum += err;                             /* the lead drop moves with the load: 0 to +0.5 mV all the time */
            const bool twice = out && s_farOut;
            s_farOut         = out;
            if (++s_farN < CFG_VTRIM_REMOTE_MEANS && !twice) {
                return;
            }
            err      = twice ? err : s_farSum / (int32_t)s_farN;   /* the first of the two may have the change in it */
            s_farSum = 0;
            s_farN   = 0u;
            if (err >= 0 && err <= 2 * CFG_VTRIM_AIM_UV) {
                return;
            }
        }
        if (!s_remote && ++s_offRow < CFG_VTRIM_RELEASE_TIMES) {
            return;
        }
        s_offRow = 0u;
    }
    const int32_t creep = s_remote || s_locked ? 0 : s_creepUv;   /* a later correction comes after the creep */
    const bool idle = !s_locked && s_lead.set == 0 && s_lead.i < 100 && s_lead.i > -100;   /* under 0.1 mA the wires drop nothing: what is left is drift too */
    s_locked = !s_remote;                                /* local: this nudge is the only one */
    if (!s_remote || idle) {
        learn(trim * kCodeUv + CFG_VTRIM_AIM_UV - creep - err);
    }
    const int32_t step = CalMath::trimCodes(err + creep, CFG_VTRIM_AIM_UV, CFG_VTRIM_LO_UV, CFG_VTRIM_HI_UV, kCodeUv);
    if (step == 0) {
        s_locked = true;
        return;
    }
    s_locked = !s_remote || (step <= 2 && step >= -2);   /* the last one: from here on by the long mean */
    const int32_t next = roomFor(trim + step, goal);
    if (next == trim) {
        return;
    }
    s_agree.last += (next - trim) * kCodeUv;   /* what the next one should say */
    setTrim(next);
    s_lead.span = false;
    s_steps++;
}

PA_COLD static void correct(uint32_t goal, uint8_t ch)
{
    correctNow(goal, ch);
    plan();
}

void Sense::task()
{
    const uint32_t goal = Setpoints::goalMv();
    if (goal < CFG_VTRIM_MIN_MV || !SourceEnable::cosOn() || !Cal::tapKnown()) {
        /* a battery or a sequence moves it: no nudge, but the drift learned so far [V] 12-29, 2.7 mV at 10 V */
        const int32_t at = goal == 0u && Setpoints::modeOn() ? Setpoints::outUv(Setpoints::vsetUserCode()) / 1000 : 0;
        setTrim(at >= (int32_t)CFG_VTRIM_MIN_MV ? keptCodes((uint32_t)at) : 0);
        Ads1115::streamStop();                           /* nothing to correct: leave the ADS to the scans */
        s_remote = false;
        s_goalMv = goal;
        return;
    }
    if (s_ask && s_bad && msSince(s_fallMs) >= CFG_SENSE_RETRY_MS) {
        s_bad = false;                                   /* try the leads again */
    }
    const bool may = s_ask && !s_bad && Relay::k1Closed() && goal >= CFG_SENSE_MIN_OUT_MV, remote = may && s_haveLead && !s_open;
    if (may && !remote && !s_scanBusy && msSince(s_dropMs) >= (s_haveLead ? CFG_SENSE_OPEN_PERIOD_MS : CFG_SENSE_QUICK_LOAD_MS) &&
        Ads1115::scan(0x04u, onScan, nullptr)) {
        s_scanBusy = true;
        s_dropMs   = millis();
        return;
    }
    if (goal != s_goalMv || remote != s_remote) {
        newGoal(goal, remote);
    }
    const uint8_t ch = s_remote ? 0u : 1u;
    (void)Ads1115::streamStart(ch);
    if (Ads1115::streamLost() != s_lostBase) {
        s_lostBase = Ads1115::streamLost();
        fall(2u);
        return;
    }
    if (s_remote && SelfTest::calOn()) {
        changed();                                       /* SENSE+ is tied to OUT+: no reading of the load until it has settled after */
        return;
    }
    const bool moving = Setpoints::vsetCode() != Setpoints::vsetTargetCode(), lim = Sense::limiting();
    if (moving && s_leadMove && !lim) {
        return;
    }
    s_leadMove = false;
    if (moving || lim) {
        changed();                                       /* output moving, or the current limit holds it */
        return;
    }
    if (s_remote && s_lead.fresh) {
        follow(goal);
        return;
    }
    if (msSince(s_changeMs) < s_wait || Ads1115::streamMs() < (s_wait < CFG_ADS_SETTLE_MS ? s_wait : CFG_ADS_SETTLE_MS)) {
        Ads1115::meanReset(Mean::Loop);
        return;
    }
    if (s_remote && !s_scanBusy && msSince(s_dropMs) >= CFG_SENSE_DROP_PERIOD_MS && Ads1115::scan(0x07u, onScan, nullptr)) {
        s_scanBusy = true;
        s_dropMs   = millis();
        return;
    }
    if (Ads1115::streamCh() != ch || Ads1115::meanN(Mean::Loop) < s_need) {
        return;
    }
    correct(goal, ch);
}

PA_COLD_DATA const Console::Cmd Sense::cmds[] = {
    {"sense", "sense [0|1]: remote sense", cmdSense},
};
const uint8_t Sense::kCmdCount = (uint8_t)(sizeof(Sense::cmds) / sizeof(Sense::cmds[0]));
