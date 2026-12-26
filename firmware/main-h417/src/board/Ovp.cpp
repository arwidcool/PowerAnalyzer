#include "board/OutputSeq.h"
#include "board/Ovp.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/Acq.h"
#include "board/Adc51701.h"
#include "board/Cal.h"
#include "board/OutCurrent.h"
#include "board/ProtectLogic.h"
#include "board/Relay.h"
#include "board/CurCal.h"
#include "board/ZeroSweep.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_age.h"

namespace {

constexpr uint32_t kEnvMaxMv = 100000u;   /* envelope bound for include/fixmath.h: OUT+ is under 20 V */

uint32_t s_limitMv = CFG_OVP_DEFAULT_MV;
uint32_t s_envMv;          /* setpoint envelope at OUT+ */
uint32_t s_envMs;
uint32_t s_lastUs;         /* micros() of the last sample request */
bool     s_reqOpen;
uint32_t s_lastMv;
uint32_t s_lastMs;
bool     s_haveSample;
bool     s_contact;        /* K1 closes with VSET 0: OUT+ goes to what the posts hold */
uint8_t  s_over;           /* samples in a row over the window */
uint8_t  s_bad;            /* failed reads in a row */
uint32_t s_samples;
uint32_t s_trips;
int32_t  s_closestMv = INT32_MAX;   /* least room under the window with the LDO on, since the last 'ovp' */

/* OUT+ for a VSET code, calibrated */
uint32_t codeToMv(uint16_t code)
{
    const int32_t t = Setpoints::outUv(code);
    return t < 0 ? 0u : (uint32_t)t / 1000u;
}

uint32_t sentMv()
{
    const uint16_t c = Setpoints::vsetCode();
    return c == 0xFFFFu ? 0u : codeToMv(c);   /* 0xFFFF = nothing written yet */
}

/* S11: OUT+ can stay up after the setpoint went down because the DUT side holds it (K1, or the cal switch in the
 * self-test). Then the LDO sources nothing. A current over CFG_OVP_HOLD_MA means the LDO does it: no hold. */
bool dutHolds()
{
    uint32_t ma;
    return (Relay::k1Closed() || SelfTest::calOn()) && OutCurrent::avgMa(ma, CFG_OVP_HOLD_AGE_MS) && ma <= CFG_OVP_HOLD_MA;
}

PA_COLD void tripSay(uint32_t mv, const char *why, bool passElement)
{
    Fault::raise(FAULT_OVP, (uint16_t)(mv > 65535u ? 65535u : mv), faultRuntimeSeverity(FAULT_OVP));
    char a[12], b[12];
    Debug::printf("\r\n  OVP TRIP: %s, %s V, limit %s V. EN_COS low%s, K1 open, VSET 0\r\n", why,
                  Debug::fixed(a, sizeof(a), (int32_t)mv, 3), Debug::fixed(b, sizeof(b), (int32_t)s_limitMv, 3),
                  passElement ? ", EN_LMR low" : "");
}

void trip(uint32_t mv, const char *why, bool passElement)
{
    SourceEnable::cos(false);
    if (passElement) {
        SourceEnable::lmr(false);
    }
    Setpoints::vsetNow0();
    Ovp::openK1();
    s_trips++;
    s_over = 0u;
    s_bad  = 0u;
    tripSay(mv, why, passElement);
}

uint32_t outOf(uint16_t code)
{
    const int32_t pin = Cal::ldoUv((int32_t)Adc51701::uvOf(code));   /* S14: LDO_VOLT line */
    const int32_t mv  = (int32_t)Fix::mulDiv<1000u, CFG_DIV_LDO_VOLT_PPM, CFG_VREF_UV>(pin < 0 ? 0u : (uint32_t)pin);
    const int32_t fix = Cal::fastFixUv((uint32_t)mv * 1000u), out = mv + (fix + (fix < 0 ? -500 : 500)) / 1000;
    return out < 0 ? 0u : (uint32_t)out;
}

/* code: the level to check, seen in 'seen' samples in a row. last: the newest one, the reading others use. */
void check(uint16_t code, uint16_t last, uint8_t seen);

void onSample(bool ok, uint8_t, uint16_t code, void *)
{
    s_reqOpen = false;
    if (!SourceEnable::lmrOn()) {
        return;
    }
    const bool cos = SourceEnable::cosOn();
    if (!ok) {
        if (s_bad < 0xFFu) {
            s_bad++;
        }
        if (s_bad >= CFG_OVP_BAD_MAX && cos) {
            trip(0u, "no OUT+ reading", false);
        }
        return;
    }
    check(code, code, 1u);
}

/* The set limit protects what is on the posts. The zero sweep goes to 13 V with the relay open: the board's own limit
 * counts then, else a 6 V limit kept over a restart trips at every start [V] 26.494. Asked at every check, nothing to put back. */
/* OUTP ON during the sweep: its LDO still stands at up to 13 V, K1 is open and closes only near 0. A 4.5 V limit tripped at 10 V [V] 26.949. */
bool sweepLeft() { return !Relay::k1Closed() && (ZeroSweep::running() || OutputSeq::state() == OutputSeq::St::Down); }
uint32_t limitNow() { return sweepLeft() || CurCal::posts() ? (uint32_t)CFG_OVP_LIMIT_MAX_MV : s_limitMv; }

void check(uint16_t code, uint16_t last, uint8_t seen)
{
    const bool cos = SourceEnable::cosOn();
    s_bad = 0u;
    s_samples++;
    const uint32_t mv = outOf(code);
    s_lastMv          = last == code ? mv : outOf(last);
    s_lastMs          = millis();
    s_haveSample      = true;

    const uint32_t dt    = s_lastMs - s_envMs;
    s_envMs              = s_lastMs;
    if (!cos && SelfTest::calOn()) {
        s_envMv = mv;   /* LDO off, cal switch closed: OUT+ is the charge on the posts (SelfTest checked OUT+ first) */
    }
    /* Without sense leads the charge on the posts is not known before K1 closes: 1000 uF at 1.2 V read 0.08 V and tripped here
     * [V] 26.829. The LDO is at 0 and passed its test with OUT+ low, so this rise is the posts'. The limit still counts. */
    if (s_contact && cos && mv > s_envMv) {
        s_envMv = mv;
    }
    s_envMv = ProtectLogic::ovpEnvelope(s_envMv, dt, sentMv(), mv, dutHolds());
    const uint32_t win = s_envMv + CFG_OVP_MARGIN_MV + Fix::mulDiv<CFG_OVP_MARGIN_PPM, 1000000u, kEnvMaxMv>(s_envMv);

    if (cos) {
        const int32_t room = (int32_t)win - (int32_t)mv;
        s_closestMv        = room < s_closestMv ? room : s_closestMv;
    }
    const bool overLimit  = mv > limitNow();
    const bool overWindow = cos && mv > win;
    if (!overLimit && !overWindow) {
        s_over = 0u;
        return;
    }
    s_over = (uint8_t)(s_over + seen);
    if (s_over >= CFG_OVP_TRIP_COUNT) {
        char w[12], e[12];
        Debug::printf("\r\n  OVP window %s V (envelope %s V, VSET code %u)", Debug::fixed(w, sizeof(w), (int32_t)win, 3),
                      Debug::fixed(e, sizeof(e), (int32_t)s_envMv, 3), (unsigned)Setpoints::vsetCode());
        trip(mv, overLimit ? "OUT+ over limit" : "OUT+ over setpoint window", !cos);
    }
}

/* "12.345" -> 12345, no float. False on junk or more than 3 decimals. */
bool parseMilli(const char *s, uint32_t &out)
{
    uint32_t whole = 0u, frac = 0u, digits = 0u;
    bool     dot = false, any = false;
    for (; *s != '\0'; s++) {
        if (*s == '.' && !dot) { dot = true; continue; }
        if (*s < '0' || *s > '9' || whole > 100000u) return false;
        any = true;
        if (dot) {
            if (++digits > 3u) return false;
            frac = frac * 10u + (uint32_t)(*s - '0');
        } else {
            whole = whole * 10u + (uint32_t)(*s - '0');
        }
    }
    for (; digits < 3u; digits++) frac *= 10u;
    out = whole * 1000u + frac;
    return any;
}

PA_COLD void cmdOvp(uint8_t argc, char **argv)
{
    char a[12], b[12];
    if (argc >= 2) {
        uint32_t mv;
        if (!parseMilli(argv[1], mv) || !Ovp::setLimit(mv)) {
            Debug::printf("  usage: ovp <%s..%s> V\r\n", Debug::fixed(a, sizeof(a), CFG_OVP_LIMIT_MIN_MV, 3),
                          Debug::fixed(b, sizeof(b), CFG_OVP_LIMIT_MAX_MV, 3));
            return;
        }
    }
    Debug::printf("  OVP limit %s V, window setpoint + %s V + %u %%", Debug::fixed(a, sizeof(a), (int32_t)s_limitMv, 3),
                  Debug::fixed(b, sizeof(b), CFG_OVP_MARGIN_MV, 3), (unsigned)(CFG_OVP_MARGIN_PPM / 10000u));
    if (s_haveSample) {
        Debug::printf(", OUT+ %s V", Debug::fixed(a, sizeof(a), (int32_t)s_lastMv, 3));
    }
    if (s_closestMv != INT32_MAX) {
        Debug::printf(", closest %s V", Debug::fixed(a, sizeof(a), s_closestMv, 3));
        s_closestMv = INT32_MAX;
    }
    Debug::printf(", trips %lu%s\r\n", (unsigned long)s_trips, Ovp::ready() ? "" : ", TPC51701 DOWN");
}

}  // namespace

PA_COLD bool Ovp::setLimit(uint32_t mv)
{
    if (mv < CFG_OVP_LIMIT_MIN_MV || mv > CFG_OVP_LIMIT_MAX_MV) {
        return false;
    }
    s_limitMv = mv;
    return true;
}

uint32_t Ovp::limitMv() { return s_limitMv; }
void     Ovp::contact(bool on) { s_contact = on; }
bool     Ovp::ready() { return Adc51701::up(); }
void     Ovp::openK1() { Relay::openK1(); }
uint32_t Ovp::codeMv(uint16_t code) { return codeToMv(code); }
uint32_t Ovp::targetMv() { return codeToMv(Setpoints::vsetTargetCode()); }
bool     Ovp::outMv(uint32_t &mv, uint32_t maxAgeMs)
{
    if (!s_haveSample || msSince(s_lastMs) > maxAgeMs) {
        return false;
    }
    mv = s_lastMv;
    return true;
}
void     Ovp::safe() { openK1(); }

void Ovp::task()
{
    if (!Adc51701::up()) {
        return;
    }
    uint16_t high, last;
    if (!SourceEnable::lmrOn()) {
        if (Acq::takeOut(high, last)) {   /* what OUT+ still holds: OutputSeq waits for it (26.560) */
            s_lastMv     = outOf(last);
            s_lastMs     = millis();
            s_haveSample = true;
        }
        s_envMv = 0u;
        s_envMs = millis();
        s_over  = 0u;
        s_bad   = 0u;
        return;
    }
    if (SourceEnable::cosOn()) {
        const uint32_t tgt = codeToMv(Setpoints::vsetTargetCode());
        if (tgt > limitNow()) {
            trip(tgt, "setpoint over limit", false);   /* refused before the output moves */
            return;
        }
    }
    if (Acq::takeOut(high, last)) {   /* streaming: every sample, the pass after it landed */
        s_lastUs = micros();
        check(high, last, CFG_OVP_TRIP_COUNT);
        return;
    }
    if (!s_reqOpen && usSince(s_lastUs) >= CFG_OVP_PERIOD_US &&
        Adc51701::read(CFG_ADC_CH_LDO_VOLT, onSample, nullptr)) {
        s_reqOpen = true;
        s_lastUs  = micros();
    }
}

PA_COLD Ladder::Status Ovp::begin()
{
    s_limitMv = CFG_OVP_DEFAULT_MV;
    s_envMs   = millis();
    return Ladder::OK;
}

PA_COLD Ladder::Status Ovp::verify(char *detail, size_t n)
{
    char a[12];
    if (!ready()) {
        Fmt::format(detail, n, "TPC51701 down: OVP blind, 'en cos 1' refused");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "limit %s V, K1 open, %lu samples %lu trips", Debug::fixed(a, sizeof(a), (int32_t)s_limitMv, 3),
             (unsigned long)s_samples, (unsigned long)s_trips);
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd Ovp::cmds[] = {
    {"ovp", "ovp [V]: over-voltage limit, trips EN_COS and K1", cmdOvp},
};
const uint8_t Ovp::kCmdCount = (uint8_t)(sizeof(Ovp::cmds) / sizeof(Ovp::cmds[0]));
