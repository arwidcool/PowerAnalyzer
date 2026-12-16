#include "board/Sense.h"

#include "board/Ads1115.h"
#include "board/Ovp.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"

namespace {

constexpr uint32_t kAdsMaxUv = CFG_ADS_FSR_UV(0u);
constexpr uint32_t kTrimMaxMv = CFG_SENSE_MAX_DROP_MV;
constexpr uint32_t kVsetMaxUv = kTrimMaxMv * CFG_CV_GAIN_PPM / 1000u;   /* VSET change for the largest trim */
constexpr int32_t  kSatUv     = (int32_t)((uint64_t)CFG_SENSE_SAT_CODE * CFG_ADS_FSR_UV(CFG_ADS_PGA_AIN0) / 32768u);

enum class Mode : uint8_t { Off, Idle, Remote, Local };

Mode     s_mode;
uint8_t  s_why;           /* FAULT_SENSE arg of the last fallback */
int32_t  s_trimMv;        /* at OUT+ */
int32_t  s_senseMv;
int32_t  s_targetMv;
int32_t  s_leadMv;
int32_t  s_retMv;
bool     s_haveLead;
bool     s_started;
uint32_t s_lostBase;
uint32_t s_startMs;       /* stream (re)start: no sample since then is not 'lost' before the ADS's own timeout */
uint32_t s_changeMs;      /* last VSET change: the sample must be taken CFG_ADS_SETTLE_MS after it */
uint32_t s_stepMs;
uint32_t s_fallMs;
uint32_t s_dropMs;
uint32_t s_steps;
uint32_t s_falls;
uint16_t s_lastUser;
bool     s_scanBusy;

int32_t codesOf(int32_t mv)
{
    const int32_t uv = Fix::mulDivS<CFG_CV_GAIN_PPM, 1000u, kTrimMaxMv>(mv);
    return Fix::mulDivS<65536u, CFG_VREF_UV, kVsetMaxUv>(uv);
}

void setTrim(int32_t mv)
{
    s_trimMv = mv;
    Setpoints::vsetTrim(codesOf(mv));
}

void fall(uint8_t why)
{
    if (s_mode != Mode::Local) {
        s_falls++;
        s_why = why;
        Fault::raise(FAULT_SENSE, why, faultRuntimeSeverity(FAULT_SENSE));
        Debug::print("\r\n  SENSE: local (");
        Debug::print(why == 1u ? "leads off or drop over max" : why == 2u ? "ADS stream lost" : "pin at full scale");
        Debug::print(")\r\n");
    }
    s_mode    = Mode::Local;
    s_fallMs  = millis();
    setTrim(0);
    s_changeMs = s_fallMs;
}

void onScan(bool ok, void *)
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
    char a[12], b[12], c[12], d[12];
    static const char *const kName[] = {"off", "idle", "remote", "local"};
    Debug::printf("  sense %s  load %s V  set %s  trim %s  max %u V", kName[(uint8_t)s_mode],
                  Debug::fixed(a, sizeof(a), s_senseMv, 3), Debug::fixed(b, sizeof(b), s_targetMv, 3),
                  Debug::fixed(c, sizeof(c), s_trimMv, 3), (unsigned)CFG_SENSE_MAX_DROP_V);
    if (s_haveLead) {
        Debug::printf("  lead drop %s V  return %s V", Debug::fixed(a, sizeof(a), s_leadMv, 3),
                      Debug::fixed(d, sizeof(d), s_retMv, 3));
    }
    Debug::printf("  steps %lu  falls %lu\r\n", (unsigned long)s_steps, (unsigned long)s_falls);
}

}  // namespace

PA_COLD bool Sense::enable(bool on)
{
    if (!on) {
        Ads1115::streamStop();
        setTrim(0);
        s_mode    = Mode::Off;
        s_started = false;
        return true;
    }
    if (!Ads1115::up()) {
        return false;
    }
    if (s_mode == Mode::Off) {
        s_mode     = Mode::Idle;
        s_started  = false;
        s_lostBase = Ads1115::streamLost();
        s_changeMs = millis();
    }
    return true;
}

bool Sense::on() { return s_mode != Mode::Off; }
bool Sense::remote() { return s_mode == Mode::Remote; }
bool Sense::dropMv(int32_t &mv)
{
    mv = s_leadMv;
    return s_haveLead;
}

void Sense::task()
{
    if (s_mode == Mode::Off) {
        return;
    }
    const uint32_t now  = millis();
    const uint16_t user = Setpoints::vsetUserCode();
    if (user != s_lastUser || Setpoints::vsetCode() != Setpoints::vsetTargetCode()) {
        s_lastUser = user;
        s_changeMs = now;                                /* output moving: wait for the taps */
    }
    s_targetMv = (int32_t)Ovp::codeMv(user);
    const bool live = SourceEnable::cosOn() && Relay::k1Closed() && s_targetMv >= (int32_t)CFG_SENSE_MIN_OUT_MV;
    if (!live) {
        if (s_trimMv != 0) {
            setTrim(0);
        }
        if (s_mode != Mode::Local) {
            s_mode = Mode::Idle;
        }
        s_changeMs = now;
        if (s_started) {
            Ads1115::streamStop();                       /* nothing to correct: leave the ADS to the scans */
            s_started = false;
        }
        return;
    }
    if (Ads1115::streamLost() != s_lostBase) {
        s_lostBase = Ads1115::streamLost();
        s_started  = false;
        fall(2u);
    }
    if (!s_started && (s_mode != Mode::Local || (uint32_t)(now - s_fallMs) >= CFG_SENSE_RETRY_MS) && Ads1115::streamStart()) {
        s_started = true;
        s_startMs = now;
    }
    uint32_t age = Ads1115::ageMs(0);
    if (age != UINT32_MAX && age > (uint32_t)(now - s_startMs)) {
        age = (uint32_t)(now - s_startMs);              /* F28 28.31: AIN0 from an old scan is not a lost stream */
    }
    if (!s_started || age == UINT32_MAX) {
        return;
    }
    if (age > CFG_SENSE_MAX_AGE_MS && Ads1115::streaming()) {
        fall(2u);
        return;
    }
    if ((uint32_t)(now - s_changeMs) < age + CFG_ADS_SETTLE_MS) {
        return;                                          /* the sample is older than the last change + settling */
    }
    if (!s_scanBusy && (uint32_t)(now - s_dropMs) >= CFG_SENSE_DROP_PERIOD_MS && Ads1115::scan(0x07u, onScan, nullptr)) {
        s_scanBusy = true;
        s_dropMs   = now;
        return;
    }
    if ((uint32_t)(now - s_stepMs) < CFG_SENSE_PERIOD_MS) {
        return;
    }
    s_stepMs = now;
    const int32_t uv   = Ads1115::uv(0);
    s_senseMv          = Fix::mulDivS<1000u, CFG_DIV_OUT_PPM, kAdsMaxUv>(uv);
    uint32_t      heldMv;
    if (Ovp::outMv(heldMv, 50u) && (int32_t)heldMv > s_targetMv + s_trimMv + (int32_t)CFG_OVP_MARGIN_MV) {
        s_changeMs = now;                                /* S11: the DUT side holds OUT+ up: not a lead fault, no trim */
        return;
    }
    const int32_t err  = s_targetMv - s_senseMv;
    const bool    full = uv >= kSatUv;
    if (full || err > (int32_t)kTrimMaxMv || err < -(int32_t)kTrimMaxMv) {
        if (s_mode != Mode::Local) {
            fall(full ? 3u : 1u);
        } else {
            s_fallMs = now;                              /* still bad: keep waiting */
        }
        return;
    }
    if (s_mode == Mode::Local) {
        if ((uint32_t)(now - s_fallMs) < CFG_SENSE_RETRY_MS) {
            return;
        }
        s_mode = Mode::Remote;                           /* leads back and plausible */
    } else if (s_mode == Mode::Idle) {
        s_mode = Mode::Remote;
    }
    if (err <= (int32_t)CFG_SENSE_DEADBAND_MV && err >= -(int32_t)CFG_SENSE_DEADBAND_MV) {
        return;
    }
    int32_t step = (err * (int32_t)CFG_SENSE_GAIN_PCT + (err > 0 ? 50 : -50)) / 100;
    int32_t trim = s_trimMv + step;
    int32_t cap = (int32_t)Ovp::limitMv() - (int32_t)CFG_SENSE_OVP_GUARD_MV - s_targetMv;   /* OVP room */
    cap         = cap < 0 ? 0 : cap;
    if (trim > cap) {
        trim = cap;
    }
    uint32_t outMv;
    if (trim > s_trimMv && Ovp::outMv(outMv, 50u) && outMv + CFG_SENSE_OVP_GUARD_MV > Ovp::limitMv()) {
        return;                                          /* OUT+ already near the limit: no raise */
    }
    trim = trim > (int32_t)kTrimMaxMv ? (int32_t)kTrimMaxMv : (trim < -(int32_t)kTrimMaxMv ? -(int32_t)kTrimMaxMv : trim);
    if (trim == s_trimMv) {
        return;
    }
    setTrim(trim);
    s_steps++;
    s_changeMs = now;
}

PA_COLD_DATA const Console::Cmd Sense::cmds[] = {
    {"sense", "sense [0|1]: remote sense", cmdSense},
};
const uint8_t Sense::kCmdCount = (uint8_t)(sizeof(Sense::cmds) / sizeof(Sense::cmds[0]));
