#include "board/Sense.h"

#include "board/Ads1115.h"
#include "board/Cal.h"
#include "board/DriftFit.h"
#include "board/CalMath.h"
#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/ProtectLogic.h"
#include "board/Relay.h"
#include "board/Retain.h"
#include "board/ScpiBoard.h"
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

constexpr uint32_t kAdsMaxUv = CFG_ADS_FSR_UV(0u);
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
int32_t  s_leadMv;
int32_t  s_retMv;
bool     s_haveLead;
uint32_t s_lostBase;
uint32_t s_changeMs;      /* last VSET change: samples count from CFG_ADS_SETTLE_MS after it */
uint32_t s_fallMs;
uint32_t s_dropMs;
uint32_t s_steps;
uint32_t s_falls;
bool     s_scanBusy;
bool     s_locked;        /* nudged once for this set voltage: kept until OUT+ has really moved */
uint32_t s_firstMs;       /* settling time of the tap for the last step */
int32_t       s_creepUv;            /* what OUT+ will still creep after the nudge */
uint8_t  s_offRow;        /* means outside the release band in a row */

void changed()
{
    s_changeMs = millis();
    s_epoch++;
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

PA_COLD void fall(uint8_t why)
{
    s_falls++;
    s_why = why;
    Fault::raise(FAULT_SENSE, why, faultRuntimeSeverity(FAULT_SENSE));
    Debug::print("\r\n  SENSE: local (");
    Debug::print(why == 1u ? "leads off or drop over max" : why == 2u ? "ADS stream lost" : "pin at full scale");
    Debug::print(")\r\n");
    s_bad    = true;
    s_remote = false;
    s_fallMs = millis();
    setTrim(keptCodes(s_goalMv));
}

PA_COLD void onScan(bool ok, void *)
{
    s_scanBusy = false;
    if (!ok) {
        return;
    }
    s_leadMv   = Fix::mulDivS<1000u, CFG_DIV_OUT_PPM, kAdsMaxUv>(Ads1115::uv(1) - Ads1115::uv(0));
    s_retMv    = Ads1115::uv(2) / 1000;
    s_haveLead = true;
}

PA_COLD void cmdSense(uint8_t argc, char **argv)
{
    if (argc >= 2 && (argv[1][0] == '0' || argv[1][0] == '1')) {
        if (!Sense::enable(argv[1][0] == '1')) {
            Debug::print("  ADS1115 down\r\n");
            return;
        }
    }
    char a[14], b[14], c[14], d[14];
    Debug::printf("  sense %s  reads %s V  set %s  trim %s mV  kept %ld uV %ld ppm  max %u V", s_remote ? "remote" : (s_ask ? "local (asked remote)" : "local"),
                  Debug::fixed(a, sizeof(a), s_outUv, 6), Debug::fixed(b, sizeof(b), (int32_t)s_goalMv, 3),
                  Debug::fixed(c, sizeof(c), Setpoints::vsetTrimNow() * kCodeUv, 3), (long)s_fit.offUv(), (long)s_fit.ppm(), (unsigned)CFG_SENSE_MAX_DROP_V);
    if (s_haveLead) {
        Debug::printf("  lead drop %s V  return %s V", Debug::fixed(a, sizeof(a), s_leadMv, 3),
                      Debug::fixed(d, sizeof(d), s_retMv, 3));
    }
    Debug::printf("  steps %lu  falls %lu  fast %ld uV\r\n", (unsigned long)s_steps, (unsigned long)s_falls, (long)ScpiBoard::fixAt(s_goalMv * 1000u));
    if (const int32_t miss = ScpiBoard::fixMiss()) {
        Debug::printf("  voltage table off by %ld uV, redo it: cal lt\r\n", (long)miss);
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
        if (!on && s_remote) {
            s_remote = false;
            setTrim(keptCodes(s_goalMv));
        }
        s_haveLead = s_haveLead && on;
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

bool Sense::remote() { return s_remote; }
bool Sense::slowUv(int32_t &uv, uint32_t &means, uint32_t &epoch)
{
    uv    = s_outUv;
    means = s_means;
    epoch = s_epoch;
    return !s_remote && s_goalMv >= CFG_FAST_DRIFT_MIN_MV && Ads1115::meanN(Mean::Loop) != 0u;   /* the fast sum covers the same time */
}
bool Sense::dropMv(int32_t &mv)
{
    mv = s_leadMv;
    return s_haveLead;
}

PA_COLD static void newGoal(uint32_t goal, bool remote)
{
    const int32_t d = (int32_t)goal - (int32_t)s_goalMv, c = d > CFG_VTRIM_CREEP_MV ? CFG_VTRIM_CREEP_MV : d < -CFG_VTRIM_CREEP_MV ? -CFG_VTRIM_CREEP_MV : d;
    s_creepUv = s_goalMv == 0u ? 0 : c * CFG_VTRIM_CREEP_UV / CFG_VTRIM_CREEP_MV;   /* none after OUTP ON [V] 26.704 */
    s_firstMs = CFG_VTRIM_FIRST_MS + (goal > s_goalMv ? goal - s_goalMv : s_goalMv - goal) * CFG_VTRIM_FIRST_MS_PER_V / 1000u;
    s_goalMv  = goal;
    s_remote  = remote;
    setTrim(keptCodes(goal));
    changed();
    s_locked = false;
    s_offRow = 0u;
}

/* A slow mean is complete: every CFG_VTRIM_HOLD_N readings of the ADS1115 */
PA_COLD static void correct(uint32_t goal, uint8_t ch)
{
    const int32_t err  = Cal::tapUv(ch, Ads1115::meanOutUv(Mean::Loop)) - (int32_t)goal * 1000;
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
    const int32_t lim = s_remote ? (int32_t)CFG_SENSE_MAX_DROP_MV * 1000 : CFG_VTRIM_MAX_MV * 1000;
    if (full || err > lim || err < -lim) {
        if (s_remote) {
            fall(full ? 3u : 1u);
        }
        return;
    }
    if (s_locked) {
        if (err < CFG_VTRIM_RELEASE_UV && err > -CFG_VTRIM_RELEASE_UV) {
            s_offRow = 0u;
            return;                                      /* keep it */
        }
        if (!s_remote && ++s_offRow < CFG_VTRIM_RELEASE_TIMES) {
            return;
        }
        s_offRow = 0u;
    }
    const int32_t creep = s_remote || s_locked ? 0 : s_creepUv;   /* a later correction comes after the creep */
    s_locked = !s_remote;                                /* local: this nudge is the only one */
    if (!s_remote) {
        learn(trim * kCodeUv + CFG_VTRIM_AIM_UV - creep - err);
    }
    int32_t step = CalMath::trimCodes(err + creep, CFG_VTRIM_AIM_UV, CFG_VTRIM_LO_UV, CFG_VTRIM_HI_UV, kCodeUv);
    if (step == 0) {
        s_locked = true;
        return;
    }
    if (s_remote && (step > CFG_VTRIM_FULL_CODES || step < -CFG_VTRIM_FULL_CODES)) {
        step = step * (int32_t)CFG_SENSE_GAIN_PCT / 100;   /* a load behind long leads: half way each time */
    }
    const int32_t most = s_remote ? kMaxRemote : kMaxLocal;
    int32_t       next = trim + step;
    next               = next > most ? most : (next < -most ? -most : next);
    if (next > trim) {                                   /* OVP room */
        const int32_t top = (int32_t)Ovp::limitMv() - (int32_t)CFG_SENSE_OVP_GUARD_MV;
        if ((int32_t)goal + next * kCodeUv / 1000 > top && s_remote) {
            return;
        }
        if (haveOut && (int32_t)outMv > top && s_remote) {
            return;                                      /* OUT+ already near the limit: no raise */
        }
    }
    if (next == trim) {
        return;
    }
    setTrim(next);
    s_steps++;
}

void Sense::task()
{
    const uint32_t goal = Setpoints::goalMv();
    if (goal < CFG_VTRIM_MIN_MV || !SourceEnable::cosOn() || !Cal::tapKnown()) {
        setTrim(0);
        Ads1115::streamStop();                           /* nothing to correct: leave the ADS to the scans */
        s_remote = false;
        s_goalMv = goal;
        return;
    }
    if (s_ask && s_bad && msSince(s_fallMs) >= CFG_SENSE_RETRY_MS) {
        s_bad = false;                                   /* try the leads again */
    }
    const bool remote = s_ask && !s_bad && Relay::k1Closed() && goal >= CFG_SENSE_MIN_OUT_MV;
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
    if (Setpoints::vsetCode() != Setpoints::vsetTargetCode() || Sense::limiting()) {
        changed();                                       /* output moving, or the current limit holds it */
        return;
    }
    if (msSince(s_changeMs) < (s_remote ? CFG_ADS_SETTLE_MS : s_firstMs) || Ads1115::streamMs() < CFG_ADS_SETTLE_MS) {
        Ads1115::meanReset(Mean::Loop);
        return;
    }
    if (s_remote && !s_scanBusy && msSince(s_dropMs) >= CFG_SENSE_DROP_PERIOD_MS && Ads1115::scan(0x07u, onScan, nullptr)) {
        s_scanBusy = true;
        s_dropMs   = millis();
        return;
    }
    if (Ads1115::streamCh() != ch || Ads1115::meanN(Mean::Loop) < (s_remote ? CFG_VTRIM_REMOTE_N : (s_locked ? CFG_VTRIM_HOLD_N : CFG_VTRIM_N))) {
        return;
    }
    correct(goal, ch);
}

PA_COLD_DATA const Console::Cmd Sense::cmds[] = {
    {"sense", "sense [0|1]: remote sense", cmdSense},
};
const uint8_t Sense::kCmdCount = (uint8_t)(sizeof(Sense::cmds) / sizeof(Sense::cmds[0]));
